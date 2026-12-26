#include "bt/engine/backtest_engine.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace bt {

BacktestEngine::BacktestEngine(BacktestConfig config) : config_(std::move(config)) {}

BacktestResult BacktestEngine::run(IDataFeed& feed, IStrategy& strategy) {
    feed.reset();

    EventQueue queue;
    ExecutionSimulator simulator(config_.execution, config_.slippage_model);
    Portfolio portfolio(config_.initial_capital, config_.max_allocation_per_symbol);

    OrderId next_order_id = 1;
    std::size_t events_processed = 0;

    while (feed.has_next() || !queue.empty()) {
        if (queue.empty()) {
            MarketEvent mev = feed.next();
            queue.push(mev.timestamp(), std::move(mev));
        }

        while (!queue.empty()) {
            // If feed has an earlier market event than queue's top, push it first
            // (In our synchronous bar loop, queue drains per-bar so this is O(1)).
            Event ev = queue.pop();
            ++events_processed;

            if (std::holds_alternative<MarketEvent>(ev.payload)) {
                const auto& mev = std::get<MarketEvent>(ev.payload);
                if (mev.is_bar()) {
                    const BarData& bar = mev.as_bar();

                    // 1. Execute any eligible resting/pending orders on this bar's open/range
                    auto fills = simulator.on_bar(bar);
                    for (auto& fill : fills) {
                        queue.push(fill.timestamp, std::move(fill));
                    }

                    // Drain immediate fills before strategy evaluates bar close
                    while (!queue.empty() && std::holds_alternative<FillEvent>(queue.peek().payload)) {
                        Event fev = queue.pop();
                        ++events_processed;
                        portfolio.on_fill(std::get<FillEvent>(fev.payload));
                    }

                    // 2. Mark portfolio to market at bar close
                    portfolio.on_market_bar(bar);

                    // 3. Generate strategy signals from this bar
                    auto signals = strategy.on_market(mev);
                    for (auto& sig : signals) {
                        queue.push(sig.timestamp, std::move(sig));
                    }

                    // 4. Convert signals to orders and submit to execution simulator
                    //    (Strict causality: simulator will not fill them until a later bar)
                    while (!queue.empty() && std::holds_alternative<SignalEvent>(queue.peek().payload)) {
                        Event sev = queue.pop();
                        ++events_processed;
                        const auto& sig = std::get<SignalEvent>(sev.payload);
                        if (auto ord = portfolio.generate_order(sig, next_order_id)) {
                            ++next_order_id;
                            queue.push(ord->timestamp, *ord);
                        }
                    }

                    while (!queue.empty() && std::holds_alternative<OrderEvent>(queue.peek().payload)) {
                        Event oev = queue.pop();
                        ++events_processed;
                        simulator.submit_order(std::get<OrderEvent>(oev.payload));
                    }

                    // 5. Record equity snapshot for this timestamp
                    portfolio.record_equity(bar.timestamp);
                }
            } else if (std::holds_alternative<FillEvent>(ev.payload)) {
                portfolio.on_fill(std::get<FillEvent>(ev.payload));
            } else if (std::holds_alternative<SignalEvent>(ev.payload)) {
                if (auto ord = portfolio.generate_order(std::get<SignalEvent>(ev.payload), next_order_id)) {
                    ++next_order_id;
                    simulator.submit_order(*ord);
                }
            } else if (std::holds_alternative<OrderEvent>(ev.payload)) {
                simulator.submit_order(std::get<OrderEvent>(ev.payload));
            }
        }
    }

    BacktestResult res;
    res.strategy_name = strategy.name();
    res.summary = compute_performance_metrics(portfolio, config_.risk_free_rate, config_.periods_per_year);
    res.trades = portfolio.trades();
    res.equity_curve = portfolio.equity_curve();
    res.events_processed = events_processed;
    return res;
}

void export_equity_curve_csv(const std::string& path, const std::vector<EquityPoint>& curve) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream out(path);
    if (!out.is_open()) {
        throw std::runtime_error("Cannot open equity curve output file: " + path);
    }
    out << "timestamp,date,cash,positions_value,total_equity,realized_pnl,unrealized_pnl,drawdown,drawdown_pct\n";
    out << std::fixed << std::setprecision(6);
    for (const auto& pt : curve) {
        out << pt.timestamp << ','
            << format_timestamp(pt.timestamp) << ','
            << pt.cash << ','
            << pt.positions_value << ','
            << pt.total_equity << ','
            << pt.realized_pnl << ','
            << pt.unrealized_pnl << ','
            << pt.drawdown << ','
            << pt.drawdown_pct << '\n';
    }
}

void export_trade_log_csv(const std::string& path,
                          const std::vector<TradeRecord>& trades,
                          const SymbolRegistry& registry) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream out(path);
    if (!out.is_open()) {
        throw std::runtime_error("Cannot open trade log output file: " + path);
    }
    out << "timestamp,date,order_id,symbol,side,quantity,price,commission,fee,slippage_cost,realized_pnl,is_closing,cash_after\n";
    out << std::fixed << std::setprecision(6);
    for (const auto& tr : trades) {
        out << tr.timestamp << ','
            << format_timestamp(tr.timestamp) << ','
            << tr.order_id << ','
            << registry.name(tr.symbol_id) << ','
            << (tr.side == Side::Buy ? "BUY" : "SELL") << ','
            << tr.quantity << ','
            << tr.price << ','
            << tr.commission << ','
            << tr.fee << ','
            << tr.slippage_cost << ','
            << tr.realized_pnl << ','
            << (tr.is_closing ? 1 : 0) << ','
            << tr.cash_after << '\n';
    }
}

void export_summary_json(const std::string& path,
                         const PerformanceSummary& s,
                         const std::string& strategy_name) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream out(path);
    if (!out.is_open()) {
        throw std::runtime_error("Cannot open summary JSON output file: " + path);
    }
    out << std::fixed << std::setprecision(6);
    out << "{\n"
        << "  \"strategy\": \"" << strategy_name << "\",\n"
        << "  \"initial_capital\": " << s.initial_capital << ",\n"
        << "  \"final_equity\": " << s.final_equity << ",\n"
        << "  \"realized_pnl\": " << s.realized_pnl << ",\n"
        << "  \"unrealized_pnl\": " << s.unrealized_pnl << ",\n"
        << "  \"total_return\": " << s.total_return << ",\n"
        << "  \"annualized_return\": " << s.annualized_return << ",\n"
        << "  \"annualized_volatility\": " << s.annualized_volatility << ",\n"
        << "  \"sharpe_ratio\": " << s.sharpe_ratio << ",\n"
        << "  \"sortino_ratio\": " << s.sortino_ratio << ",\n"
        << "  \"max_drawdown\": " << s.max_drawdown << ",\n"
        << "  \"max_drawdown_pct\": " << s.max_drawdown_pct << ",\n"
        << "  \"max_drawdown_duration_days\": " << s.max_drawdown_duration_days << ",\n"
        << "  \"total_trades\": " << s.total_trades << ",\n"
        << "  \"closing_trades\": " << s.closing_trades << ",\n"
        << "  \"winning_trades\": " << s.winning_trades << ",\n"
        << "  \"losing_trades\": " << s.losing_trades << ",\n"
        << "  \"win_rate\": " << s.win_rate << ",\n"
        << "  \"turnover\": " << s.turnover << ",\n"
        << "  \"total_commission\": " << s.total_commission << ",\n"
        << "  \"total_fees\": " << s.total_fees << ",\n"
        << "  \"total_slippage\": " << s.total_slippage << ",\n"
        << "  \"total_transaction_costs\": " << s.total_transaction_costs << "\n"
        << "}\n";
}

} // namespace bt
