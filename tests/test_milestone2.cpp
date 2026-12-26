#include "test_framework.hpp"

#include "bt/execution/simulator.hpp"

#include <memory>

TEST_CASE("ExecutionSimulator enforces no look-ahead bias and latency") {
    bt::ExecutionConfig cfg;
    cfg.latency_ns = 86400LL * 1'000'000'000LL * 2; // 2 days latency
    bt::ExecutionSimulator sim(cfg, std::make_shared<bt::FixedSlippage>(0.0));

    bt::OrderEvent ord;
    ord.timestamp = bt::parse_timestamp_ns("2024-01-02");
    ord.order_id = 1;
    ord.symbol_id = 0;
    ord.side = bt::Side::Buy;
    ord.type = bt::OrderType::Market;
    ord.quantity = 10.0;
    sim.submit_order(ord);

    // Same bar (t=Jan 2): must NOT fill
    auto f0 = sim.on_bar(bt::BarData{bt::parse_timestamp_ns("2024-01-02"), 0, 100, 102, 99, 101, 1000});
    REQUIRE(f0.empty());

    // Next bar (t=Jan 3): latency is 2 days, so active_at=Jan 4 -> must NOT fill
    auto f1 = sim.on_bar(bt::BarData{bt::parse_timestamp_ns("2024-01-03"), 0, 102, 104, 101, 103, 1000});
    REQUIRE(f1.empty());

    // Bar t=Jan 4: latency elapsed -> fills at open=105
    auto f2 = sim.on_bar(bt::BarData{bt::parse_timestamp_ns("2024-01-04"), 0, 105, 107, 104, 106, 1000});
    REQUIRE(f2.size() == 1);
    REQUIRE_NEAR(f2[0].fill_price, 105.0, 1e-9);
    REQUIRE_NEAR(f2[0].fill_qty, 10.0, 1e-9);
    REQUIRE(sim.pending_order_count() == 0);
}

TEST_CASE("ExecutionSimulator models partial fills from bar volume") {
    bt::ExecutionConfig cfg;
    cfg.max_participation_rate = 0.1; // Max 10% of bar volume
    bt::ExecutionSimulator sim(cfg, std::make_shared<bt::FixedSlippage>(0.0));

    bt::OrderEvent ord;
    ord.timestamp = 100;
    ord.order_id = 1;
    ord.symbol_id = 0;
    ord.side = bt::Side::Buy;
    ord.type = bt::OrderType::Market;
    ord.quantity = 150.0;
    sim.submit_order(ord);

    // Bar volume = 1000 -> max fillable = 100
    auto f1 = sim.on_bar(bt::BarData{200, 0, 50.0, 52.0, 49.0, 51.0, 1000.0});
    REQUIRE(f1.size() == 1);
    REQUIRE_NEAR(f1[0].fill_qty, 100.0, 1e-9);
    REQUIRE(sim.pending_order_count() == 1);

    // Next bar volume = 800 -> max fillable = 80 -> remaining 50 fills
    auto f2 = sim.on_bar(bt::BarData{300, 0, 51.0, 53.0, 50.0, 52.0, 800.0});
    REQUIRE(f2.size() == 1);
    REQUIRE_NEAR(f2[0].fill_qty, 50.0, 1e-9);
    REQUIRE(sim.pending_order_count() == 0);
}

TEST_CASE("ExecutionSimulator handles limit and stop orders") {
    bt::ExecutionConfig cfg;
    bt::ExecutionSimulator sim(cfg, std::make_shared<bt::FixedSlippage>(0.0));

    bt::OrderEvent buy_limit{100, 100, 1, 0, bt::Side::Buy, bt::OrderType::Limit, 10.0, 95.0, 0.0};
    bt::OrderEvent sell_stop{100, 100, 2, 0, bt::Side::Sell, bt::OrderType::Stop, 10.0, 0.0, 98.0};
    sim.submit_order(buy_limit);
    sim.submit_order(sell_stop);

    // Bar low=96 (limit 95 not hit), low=96 <= stop 98 (sell stop triggers at min(open=100, 98)=98)
    auto f1 = sim.on_bar(bt::BarData{200, 0, 100.0, 102.0, 96.0, 97.0, 1000.0});
    REQUIRE(f1.size() == 1);
    REQUIRE(f1[0].order_id == 2);
    REQUIRE_NEAR(f1[0].fill_price, 98.0, 1e-9);

    // Next bar low=94 <= limit 95 -> buy limit fills at min(open=97, 95)=95
    auto f2 = sim.on_bar(bt::BarData{300, 0, 97.0, 98.0, 94.0, 96.0, 1000.0});
    REQUIRE(f2.size() == 1);
    REQUIRE(f2[0].order_id == 1);
    REQUIRE_NEAR(f2[0].fill_price, 95.0, 1e-9);
}

TEST_CASE("Slippage models and transaction costs calculate accurately") {
    bt::ExecutionConfig cfg;
    cfg.costs.commission_per_share = 0.01;
    cfg.costs.min_commission = 1.0;
    cfg.costs.exchange_fee_rate = 0.0001; // 1 bp
    cfg.costs.spread_bps = 10.0;          // 10 bps full -> 5 bps half = 0.0005

    // Fixed slippage $0.05
    bt::ExecutionSimulator sim(cfg, std::make_shared<bt::FixedSlippage>(0.05));
    sim.submit_order(bt::OrderEvent{100, 100, 1, 0, bt::Side::Buy, bt::OrderType::Market, 50.0, 0.0, 0.0});

    auto fills = sim.on_bar(bt::BarData{200, 0, 100.0, 101.0, 99.0, 100.5, 10000.0});
    REQUIRE(fills.size() == 1);
    // ref=100, half_spread=0.05, slip=0.05 -> fill_price=100.10
    REQUIRE_NEAR(fills[0].fill_price, 100.10, 1e-9);
    // raw comm = 50 * 0.01 = 0.50 < min 1.0 -> commission = 1.0
    REQUIRE_NEAR(fills[0].commission, 1.0, 1e-9);
    // fee = 100 * 50 * 0.0001 = 0.50
    REQUIRE_NEAR(fills[0].fee, 0.50, 1e-9);
    REQUIRE_NEAR(fills[0].slippage_cost, 2.50, 1e-9);

    // Percentage and Volume-based slippage unit checks
    bt::PercentageSlippage pct(0.001);
    REQUIRE_NEAR(pct.compute_slippage(200.0, 100.0, 10000.0), 0.20, 1e-9);

    bt::VolumeBasedSlippage vol(0.1, 0.05);
    // sqrt(100/10000) = 0.1 -> rate = 0.01 -> 100 * 0.01 = 1.0
    REQUIRE_NEAR(vol.compute_slippage(100.0, 100.0, 10000.0), 1.0, 1e-9);
}
