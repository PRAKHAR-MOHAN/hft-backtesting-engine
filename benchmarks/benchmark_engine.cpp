#include "bt/core/types.hpp"
#include "bt/data/data_feed.hpp"
#include "bt/engine/backtest_engine.hpp"
#include "bt/strategy/ma_crossover.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <vector>

namespace {

/// In-memory synthetic multi-symbol bar feed for pure engine throughput benchmarking.
class SyntheticBarFeed final : public bt::IDataFeed {
public:
    SyntheticBarFeed(std::size_t num_symbols, std::size_t bars_per_symbol) {
        bars_.reserve(num_symbols * bars_per_symbol);
        constexpr bt::Timestamp kBaseTs = 1704153600LL * 1'000'000'000LL; // 2024-01-02
        constexpr bt::Timestamp kStepNs = 60LL * 1'000'000'000LL;         // 1-minute bars

        for (std::size_t t = 0; t < bars_per_symbol; ++t) {
            const bt::Timestamp ts = kBaseTs + static_cast<bt::Timestamp>(t) * kStepNs;
            for (std::size_t s = 0; s < num_symbols; ++s) {
                const double base = 100.0 + static_cast<double>(s) * 20.0;
                const double wave = 5.0 * ((t % 40 < 20) ? 1.0 : -1.0) * 0.02 * static_cast<double>(t % 20);
                const double close = base + wave;
                bars_.push_back(bt::BarData{
                    ts,
                    static_cast<bt::SymbolId>(s),
                    close - 0.1,
                    close + 0.3,
                    close - 0.3,
                    close,
                    100000.0,
                });
            }
        }
    }

    bool has_next() const override { return idx_ < bars_.size(); }
    bt::MarketEvent next() override { return bt::MarketEvent{bars_[idx_++]}; }
    void reset() override { idx_ = 0; }
    std::size_t total_events() const override { return bars_.size(); }

private:
    std::vector<bt::BarData> bars_;
    std::size_t idx_{0};
};

} // namespace

int main() {
    constexpr std::size_t kSymbols = 4;
    constexpr std::size_t kBarsPerSymbol = 50000; // 200,000 market bars total

    SyntheticBarFeed feed(kSymbols, kBarsPerSymbol);

    bt::BacktestConfig cfg;
    cfg.initial_capital = 1'000'000.0;
    cfg.max_allocation_per_symbol = 0.24;
    cfg.execution.costs.commission_rate = 0.0005;
    cfg.slippage_model = std::make_shared<bt::PercentageSlippage>(0.0001);

    bt::BacktestEngine engine(cfg);
    bt::MovingAverageCrossoverStrategy strategy(10, 30);

    const auto t0 = std::chrono::steady_clock::now();
    const bt::BacktestResult res = engine.run(feed, strategy);
    const auto t1 = std::chrono::steady_clock::now();

    const double elapsed_sec = std::chrono::duration<double>(t1 - t0).count();
    const double bars_per_sec = static_cast<double>(feed.total_events()) / elapsed_sec;
    const double events_per_sec = static_cast<double>(res.events_processed) / elapsed_sec;
    const double ns_per_event = (elapsed_sec * 1e9) / static_cast<double>(res.events_processed);

    std::cout << std::fixed << std::setprecision(2)
              << "=== Engine Throughput Benchmark ===\n"
              << "Market Bars     : " << feed.total_events() << "\n"
              << "Total Events    : " << res.events_processed << "\n"
              << "Trades Executed : " << res.trades.size() << "\n"
              << "Elapsed Time    : " << (elapsed_sec * 1000.0) << " ms\n"
              << "Bars / sec      : " << bars_per_sec << "\n"
              << "Events / sec    : " << events_per_sec << "\n"
              << "Latency / event : " << ns_per_event << " ns\n";
    return 0;
}
