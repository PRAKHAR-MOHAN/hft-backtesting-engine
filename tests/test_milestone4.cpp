#include "test_framework.hpp"

#include "bt/data/data_feed.hpp"
#include "bt/engine/backtest_engine.hpp"
#include "bt/strategy/buy_and_hold.hpp"
#include "bt/strategy/ma_crossover.hpp"
#include "bt/strategy/mean_reversion.hpp"
#include "bt/strategy/momentum.hpp"

TEST_CASE("BacktestEngine is deterministic across repeated runs") {
    bt::SymbolRegistry reg1;
    bt::CSVBarFeed feed1(reg1);
    feed1.load_csv("AAPL", "data/AAPL.csv");
    feed1.load_csv("MSFT", "data/MSFT.csv");

    bt::BacktestConfig cfg;
    cfg.initial_capital = 100000.0;
    cfg.max_allocation_per_symbol = 0.45;
    cfg.execution.costs.commission_rate = 0.0005;
    cfg.slippage_model = std::make_shared<bt::PercentageSlippage>(0.0002);

    bt::BacktestEngine engine1(cfg);
    bt::MovingAverageCrossoverStrategy strat1(2, 4);
    const auto r1 = engine1.run(feed1, strat1);

    bt::SymbolRegistry reg2;
    bt::CSVBarFeed feed2(reg2);
    feed2.load_csv("AAPL", "data/AAPL.csv");
    feed2.load_csv("MSFT", "data/MSFT.csv");

    bt::BacktestEngine engine2(cfg);
    bt::MovingAverageCrossoverStrategy strat2(2, 4);
    const auto r2 = engine2.run(feed2, strat2);

    REQUIRE_NEAR(r1.summary.final_equity, r2.summary.final_equity, 1e-12);
    REQUIRE(r1.trades.size() == r2.trades.size());
    REQUIRE(r1.equity_curve.size() == r2.equity_curve.size());
    for (std::size_t i = 0; i < r1.equity_curve.size(); ++i) {
        REQUIRE_NEAR(r1.equity_curve[i].total_equity, r2.equity_curve[i].total_equity, 1e-12);
    }
}

TEST_CASE("All four strategies execute cleanly end-to-end") {
    bt::SymbolRegistry reg;
    bt::CSVBarFeed feed(reg);
    feed.load_csv("AAPL", "data/AAPL.csv");

    bt::BacktestConfig cfg;
    cfg.initial_capital = 50000.0;
    cfg.slippage_model = std::make_shared<bt::FixedSlippage>(0.01);
    bt::BacktestEngine engine(cfg);

    bt::BuyAndHoldStrategy s1;
    bt::MovingAverageCrossoverStrategy s2(2, 4);
    bt::MeanReversionStrategy s3(3, 1.0, 0.2);
    bt::MomentumStrategy s4(3, 0.005);

    const auto r1 = engine.run(feed, s1);
    const auto r2 = engine.run(feed, s2);
    const auto r3 = engine.run(feed, s3);
    const auto r4 = engine.run(feed, s4);

    REQUIRE(r1.equity_curve.size() == 10);
    REQUIRE(r1.trades.size() == 1); // Buy and hold enters once
    REQUIRE(r2.equity_curve.size() == 10);
    REQUIRE(r3.equity_curve.size() == 10);
    REQUIRE(r4.equity_curve.size() == 10);
}
