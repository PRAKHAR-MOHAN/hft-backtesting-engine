#pragma once

#include "bt/core/event_queue.hpp"
#include "bt/core/types.hpp"
#include "bt/data/data_feed.hpp"
#include "bt/execution/simulator.hpp"
#include "bt/portfolio/metrics.hpp"
#include "bt/portfolio/portfolio.hpp"
#include "bt/strategy/strategy.hpp"

#include <memory>
#include <string>
#include <vector>

namespace bt {

struct BacktestConfig {
    double initial_capital{100000.0};
    double max_allocation_per_symbol{0.95};
    double risk_free_rate{0.0};
    double periods_per_year{252.0};
    ExecutionConfig execution{};
    std::shared_ptr<ISlippageModel> slippage_model{};
};

struct BacktestResult {
    std::string strategy_name;
    PerformanceSummary summary;
    std::vector<TradeRecord> trades;
    std::vector<EquityPoint> equity_curve;
    std::size_t events_processed{0};
};

class BacktestEngine {
public:
    explicit BacktestEngine(BacktestConfig config);

    BacktestResult run(IDataFeed& feed, IStrategy& strategy);

private:
    BacktestConfig config_;
};

void export_equity_curve_csv(const std::string& path, const std::vector<EquityPoint>& curve);
void export_trade_log_csv(const std::string& path,
                          const std::vector<TradeRecord>& trades,
                          const SymbolRegistry& registry);
void export_summary_json(const std::string& path,
                         const PerformanceSummary& summary,
                         const std::string& strategy_name);

} // namespace bt
