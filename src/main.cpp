#include "bt/data/data_feed.hpp"
#include "bt/engine/backtest_engine.hpp"
#include "bt/strategy/buy_and_hold.hpp"
#include "bt/strategy/ma_crossover.hpp"
#include "bt/strategy/mean_reversion.hpp"
#include "bt/strategy/momentum.hpp"

#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

void print_usage() {
    std::cout << "Usage: backtester [options]\n"
              << "  --strategy <buy_and_hold|ma_crossover|mean_reversion|momentum>\n"
              << "  --symbol <SYM=path.csv>   (repeatable)\n"
              << "  --start <YYYY-MM-DD>\n"
              << "  --end <YYYY-MM-DD>\n"
              << "  --capital <amount>        (default: 100000)\n"
              << "  --slippage-type <fixed|pct|volume> (default: pct)\n"
              << "  --slippage <value>        (default: 0.0002)\n"
              << "  --commission <per_share>  (default: 0.0)\n"
              << "  --commission-rate <rate>  (default: 0.0005)\n"
              << "  --spread-bps <bps>        (default: 2.0)\n"
              << "  --latency-sec <seconds>   (default: 0)\n"
              << "  --participation <0..1>    (default: 0.25)\n"
              << "  --fast <int>              (MA fast window, default: 10)\n"
              << "  --slow <int>              (MA slow window, default: 30)\n"
              << "  --window <int>            (MeanRev/Momentum window, default: 20)\n"
              << "  --entry-z <double>        (MeanRev entry z, default: 1.5)\n"
              << "  --threshold <double>      (Momentum threshold, default: 0.01)\n"
              << "  --out-dir <dir>           (default: output)\n";
}

} // namespace

int main(int argc, char* argv[]) {
    std::string strategy_name = "ma_crossover";
    std::vector<std::pair<std::string, std::string>> symbol_files;
    std::optional<bt::Timestamp> start_ts;
    std::optional<bt::Timestamp> end_ts;

    double capital = 100000.0;
    std::string slippage_type = "pct";
    double slippage_val = 0.0002;
    double commission_per_share = 0.0;
    double commission_rate = 0.0005;
    double spread_bps = 2.0;
    bt::Timestamp latency_sec = 0;
    double participation = 0.25;

    std::size_t fast_w = 10;
    std::size_t slow_w = 30;
    std::size_t window = 20;
    double entry_z = 1.5;
    double threshold = 0.01;
    std::string out_dir = "output";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next_val = [&](const std::string& flag) -> std::string {
            if (i + 1 >= argc) {
                throw std::runtime_error("Missing value for " + flag);
            }
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            print_usage();
            return 0;
        } else if (arg == "--strategy") {
            strategy_name = next_val(arg);
        } else if (arg == "--symbol") {
            std::string spec = next_val(arg);
            auto pos = spec.find('=');
            if (pos == std::string::npos) {
                throw std::runtime_error("Invalid --symbol format (expected SYM=path): " + spec);
            }
            symbol_files.emplace_back(spec.substr(0, pos), spec.substr(pos + 1));
        } else if (arg == "--start") {
            start_ts = bt::parse_timestamp_ns(next_val(arg));
        } else if (arg == "--end") {
            end_ts = bt::parse_timestamp_ns(next_val(arg));
        } else if (arg == "--capital") {
            capital = std::stod(next_val(arg));
        } else if (arg == "--slippage-type") {
            slippage_type = next_val(arg);
        } else if (arg == "--slippage") {
            slippage_val = std::stod(next_val(arg));
        } else if (arg == "--commission") {
            commission_per_share = std::stod(next_val(arg));
        } else if (arg == "--commission-rate") {
            commission_rate = std::stod(next_val(arg));
        } else if (arg == "--spread-bps") {
            spread_bps = std::stod(next_val(arg));
        } else if (arg == "--latency-sec") {
            latency_sec = std::stoll(next_val(arg));
        } else if (arg == "--participation") {
            participation = std::stod(next_val(arg));
        } else if (arg == "--fast") {
            fast_w = std::stoul(next_val(arg));
        } else if (arg == "--slow") {
            slow_w = std::stoul(next_val(arg));
        } else if (arg == "--window") {
            window = std::stoul(next_val(arg));
        } else if (arg == "--entry-z") {
            entry_z = std::stod(next_val(arg));
        } else if (arg == "--threshold") {
            threshold = std::stod(next_val(arg));
        } else if (arg == "--out-dir") {
            out_dir = next_val(arg);
        } else {
            std::cerr << "Unknown argument: " << arg << "\n";
            print_usage();
            return 1;
        }
    }

    if (symbol_files.empty()) {
        symbol_files.emplace_back("AAPL", "data/AAPL_252.csv");
    }

    bt::SymbolRegistry registry;
    bt::CSVBarFeed feed(registry, start_ts, end_ts);
    for (const auto& [sym, path] : symbol_files) {
        feed.load_csv(sym, path);
    }

    std::unique_ptr<bt::IStrategy> strategy;
    if (strategy_name == "buy_and_hold") {
        strategy = std::make_unique<bt::BuyAndHoldStrategy>();
    } else if (strategy_name == "ma_crossover") {
        strategy = std::make_unique<bt::MovingAverageCrossoverStrategy>(fast_w, slow_w);
    } else if (strategy_name == "mean_reversion") {
        strategy = std::make_unique<bt::MeanReversionStrategy>(window, entry_z, 0.25);
    } else if (strategy_name == "momentum") {
        strategy = std::make_unique<bt::MomentumStrategy>(window, threshold);
    } else {
        std::cerr << "Unknown strategy: " << strategy_name << "\n";
        return 1;
    }

    std::shared_ptr<bt::ISlippageModel> slip_model;
    if (slippage_type == "fixed") {
        slip_model = std::make_shared<bt::FixedSlippage>(slippage_val);
    } else if (slippage_type == "pct") {
        slip_model = std::make_shared<bt::PercentageSlippage>(slippage_val);
    } else if (slippage_type == "volume") {
        slip_model = std::make_shared<bt::VolumeBasedSlippage>(slippage_val, 0.05);
    } else {
        std::cerr << "Unknown slippage type: " << slippage_type << "\n";
        return 1;
    }

    bt::BacktestConfig cfg;
    cfg.initial_capital = capital;
    cfg.max_allocation_per_symbol = 0.95 / static_cast<double>(symbol_files.size());
    cfg.execution.latency_ns = latency_sec * 1'000'000'000LL;
    cfg.execution.max_participation_rate = participation;
    cfg.execution.costs.commission_per_share = commission_per_share;
    cfg.execution.costs.commission_rate = commission_rate;
    cfg.execution.costs.spread_bps = spread_bps;
    cfg.slippage_model = slip_model;

    bt::BacktestEngine engine(cfg);
    const bt::BacktestResult res = engine.run(feed, *strategy);

    bt::export_equity_curve_csv(out_dir + "/equity_curve.csv", res.equity_curve);
    bt::export_trade_log_csv(out_dir + "/trade_log.csv", res.trades, registry);
    bt::export_summary_json(out_dir + "/summary.json", res.summary, res.strategy_name);

    const auto& s = res.summary;
    std::cout << std::fixed << std::setprecision(2)
              << "=== Backtest Summary (" << res.strategy_name << ") ===\n"
              << "Initial Capital : $" << s.initial_capital << "\n"
              << "Final Equity    : $" << s.final_equity << "\n"
              << "Total Return    : " << (s.total_return * 100.0) << "%\n"
              << "Annualized Ret  : " << (s.annualized_return * 100.0) << "%\n"
              << "Annualized Vol  : " << (s.annualized_volatility * 100.0) << "%\n"
              << "Sharpe Ratio    : " << std::setprecision(3) << s.sharpe_ratio << "\n"
              << "Sortino Ratio   : " << s.sortino_ratio << "\n"
              << "Max Drawdown    : $" << std::setprecision(2) << s.max_drawdown
              << " (" << (s.max_drawdown_pct * 100.0) << "%)\n"
              << "Total Trades    : " << s.total_trades << " (Win rate: " << (s.win_rate * 100.0) << "%)\n"
              << "Total Costs     : $" << s.total_transaction_costs << "\n"
              << "Events Processed: " << res.events_processed << "\n";
    return 0;
}
