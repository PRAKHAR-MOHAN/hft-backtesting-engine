#include "test_framework.hpp"

#include "bt/core/event_queue.hpp"
#include "bt/core/events.hpp"
#include "bt/core/types.hpp"
#include "bt/data/data_feed.hpp"

#include <variant>
#include <vector>

TEST_CASE("Timestamp parsing and formatting round-trip") {
    const bt::Timestamp d1 = bt::parse_timestamp_ns("2024-01-02");
    const bt::Timestamp d2 = bt::parse_timestamp_ns("2024-01-03");
    REQUIRE(d2 - d1 == 86400LL * 1'000'000'000LL);
    REQUIRE(bt::format_timestamp(d1) == "2024-01-02");

    const bt::Timestamp dt = bt::parse_timestamp_ns("2024-01-02T09:30:00");
    REQUIRE(bt::format_timestamp(dt) == "2024-01-02T09:30:00Z");
}

TEST_CASE("SymbolRegistry assigns deterministic IDs") {
    bt::SymbolRegistry reg;
    const auto aapl = reg.get_or_register("AAPL");
    const auto msft = reg.get_or_register("MSFT");
    REQUIRE(aapl == 0);
    REQUIRE(msft == 1);
    REQUIRE(reg.get_or_register("AAPL") == 0);
    REQUIRE(reg.name(aapl) == "AAPL");
    REQUIRE(reg.find("MSFT") == 1);
    REQUIRE(reg.find("GOOG") == bt::kInvalidSymbolId);
}

TEST_CASE("EventQueue orders by timestamp then FIFO sequence") {
    bt::EventQueue q;
    q.push(200, bt::SignalEvent{200, 0, bt::SignalDirection::Long, 1.0});
    q.push(100, bt::SignalEvent{100, 0, bt::SignalDirection::Long, 0.5});
    q.push(100, bt::SignalEvent{100, 1, bt::SignalDirection::Short, 0.8});

    REQUIRE(q.size() == 3);
    const auto e1 = q.pop();
    const auto e2 = q.pop();
    const auto e3 = q.pop();

    REQUIRE(e1.timestamp == 100);
    REQUIRE(std::get<bt::SignalEvent>(e1.payload).symbol_id == 0);
    REQUIRE(e2.timestamp == 100);
    REQUIRE(std::get<bt::SignalEvent>(e2.payload).symbol_id == 1);
    REQUIRE(e3.timestamp == 200);
    REQUIRE(q.empty());
}

TEST_CASE("CSVBarFeed replays multiple symbols in timestamp order") {
    bt::SymbolRegistry reg;
    bt::CSVBarFeed feed(reg);
    feed.load_csv("AAPL", "data/AAPL.csv");
    feed.load_csv("MSFT", "data/MSFT.csv");

    REQUIRE(feed.total_events() == 20);

    std::vector<bt::MarketEvent> events;
    while (feed.has_next()) {
        events.push_back(feed.next());
    }
    REQUIRE(events.size() == 20);

    // Verify monotonic timestamps and deterministic symbol tie-breaking (AAPL=0 before MSFT=1)
    for (std::size_t i = 1; i < events.size(); ++i) {
        REQUIRE(events[i].timestamp() >= events[i - 1].timestamp());
        if (events[i].timestamp() == events[i - 1].timestamp()) {
            REQUIRE(events[i].symbol_id() > events[i - 1].symbol_id());
        }
    }

    // Verify reset() produces identical sequence
    feed.reset();
    std::size_t idx = 0;
    while (feed.has_next()) {
        const auto ev = feed.next();
        REQUIRE(ev.timestamp() == events[idx].timestamp());
        REQUIRE(ev.symbol_id() == events[idx].symbol_id());
        ++idx;
    }
    REQUIRE(idx == 20);
}

TEST_CASE("CSVBarFeed respects date range filter") {
    bt::SymbolRegistry reg;
    const auto start = bt::parse_timestamp_ns("2024-01-05");
    const auto end = bt::parse_timestamp_ns("2024-01-10");
    bt::CSVBarFeed feed(reg, start, end);
    feed.load_csv("AAPL", "data/AAPL.csv");

    // Dates in AAPL.csv between 2024-01-05 and 2024-01-10: Jan 5, 8, 9, 10 -> 4 bars
    REQUIRE(feed.total_events() == 4);
}
