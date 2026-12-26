#pragma once

#include "bt/core/types.hpp"

#include <variant>

namespace bt {

struct BarData {
    Timestamp timestamp{0};
    SymbolId symbol_id{kInvalidSymbolId};
    Price open{0.0};
    Price high{0.0};
    Price low{0.0};
    Price close{0.0};
    Quantity volume{0.0};
};

/// Reserved for future tick-level L1 quote/trade replay.
struct TickData {
    Timestamp timestamp{0};
    SymbolId symbol_id{kInvalidSymbolId};
    Price bid{0.0};
    Price ask{0.0};
    Quantity bid_size{0.0};
    Quantity ask_size{0.0};
    Price last_price{0.0};
    Quantity last_size{0.0};
};

using MarketDataPayload = std::variant<BarData, TickData>;

struct MarketEvent {
    MarketDataPayload data;

    Timestamp timestamp() const noexcept {
        return std::visit([](const auto& d) { return d.timestamp; }, data);
    }

    SymbolId symbol_id() const noexcept {
        return std::visit([](const auto& d) { return d.symbol_id; }, data);
    }

    bool is_bar() const noexcept {
        return std::holds_alternative<BarData>(data);
    }

    const BarData& as_bar() const {
        return std::get<BarData>(data);
    }
};

struct SignalEvent {
    Timestamp timestamp{0};
    SymbolId symbol_id{kInvalidSymbolId};
    SignalDirection direction{SignalDirection::Flat};
    double strength{1.0};
};

struct OrderEvent {
    Timestamp timestamp{0};   // Time the order was created
    Timestamp active_at{0};   // Earliest timestamp the order may execute (causality + latency)
    OrderId order_id{0};
    SymbolId symbol_id{kInvalidSymbolId};
    Side side{Side::Buy};
    OrderType type{OrderType::Market};
    Quantity quantity{0.0};
    Price limit_price{0.0};
    Price stop_price{0.0};
};

struct FillEvent {
    Timestamp timestamp{0};
    OrderId order_id{0};
    SymbolId symbol_id{kInvalidSymbolId};
    Side side{Side::Buy};
    Quantity fill_qty{0.0};
    Price fill_price{0.0};
    double commission{0.0};
    double fee{0.0};
    double slippage_cost{0.0};
};

using EventPayload = std::variant<MarketEvent, SignalEvent, OrderEvent, FillEvent>;

struct Event {
    Timestamp timestamp{0};
    SequenceId seq{0};
    EventPayload payload;
};

} // namespace bt
