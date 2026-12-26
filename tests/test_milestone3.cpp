#include "test_framework.hpp"

#include "bt/portfolio/metrics.hpp"
#include "bt/portfolio/portfolio.hpp"

TEST_CASE("Portfolio tracks realized and unrealized PnL accurately") {
    bt::Portfolio pf(10000.0);

    // Buy 10 shares at 100 with $1 commission
    pf.on_fill(bt::FillEvent{100, 1, 0, bt::Side::Buy, 10.0, 100.0, 1.0, 0.0, 0.0});
    REQUIRE_NEAR(pf.cash(), 10000.0 - 1000.0 - 1.0, 1e-9);
    REQUIRE_NEAR(pf.total_unrealized_pnl(), 0.0, 1e-9);

    // Mark to market at 110 -> unrealized = +100
    pf.on_market_bar(bt::BarData{200, 0, 105, 112, 104, 110.0, 1000});
    REQUIRE_NEAR(pf.total_unrealized_pnl(), 100.0, 1e-9);
    REQUIRE_NEAR(pf.total_equity(), 8999.0 + 1100.0, 1e-9);

    // Sell 5 shares at 120 with $1 commission -> realized gross = (120-100)*5 = 100
    pf.on_fill(bt::FillEvent{300, 2, 0, bt::Side::Sell, 5.0, 120.0, 1.0, 0.0, 0.0});
    REQUIRE_NEAR(pf.total_realized_pnl(), 100.0, 1e-9);
    REQUIRE_NEAR(pf.total_unrealized_pnl(), 100.0, 1e-9); // remaining 5 * (120 - 100)
    REQUIRE_NEAR(pf.cash(), 8999.0 + 600.0 - 1.0, 1e-9);
}

TEST_CASE("PerformanceMetrics computes drawdown, Sharpe, and win rate") {
    bt::Portfolio pf(100.0);
    constexpr bt::Timestamp kDay = 86400LL * 1'000'000'000LL;

    // Day 0: equity 100
    pf.record_equity(0);
    // Day 1: buy 1 @ 100, price rises to 120 -> equity 120
    pf.on_fill(bt::FillEvent{kDay, 1, 0, bt::Side::Buy, 1.0, 100.0, 0.0, 0.0, 0.0});
    pf.on_market_bar(bt::BarData{kDay, 0, 100, 120, 100, 120.0, 100});
    pf.record_equity(kDay);

    // Day 2: price drops to 90 -> equity 90 (drawdown from 120 = 30, 25%)
    pf.on_market_bar(bt::BarData{2 * kDay, 0, 120, 120, 90, 90.0, 100});
    pf.record_equity(2 * kDay);

    // Day 3: sell @ 110 -> equity 110 (winning closing trade)
    pf.on_fill(bt::FillEvent{3 * kDay, 2, 0, bt::Side::Sell, 1.0, 110.0, 0.0, 0.0, 0.0});
    pf.record_equity(3 * kDay);

    const auto m = bt::compute_performance_metrics(pf, 0.0, 252.0);
    REQUIRE_NEAR(m.final_equity, 110.0, 1e-9);
    REQUIRE_NEAR(m.total_return, 0.10, 1e-9);
    REQUIRE_NEAR(m.max_drawdown, 30.0, 1e-9);
    REQUIRE_NEAR(m.max_drawdown_pct, 0.25, 1e-9);
    REQUIRE_NEAR(m.max_drawdown_duration_days, 2.0, 1e-9);
    REQUIRE(m.closing_trades == 1);
    REQUIRE(m.winning_trades == 1);
    REQUIRE_NEAR(m.win_rate, 1.0, 1e-9);
    REQUIRE(m.sharpe_ratio > 0.0);
}
