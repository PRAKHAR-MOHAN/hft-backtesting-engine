#pragma once

#include "bt/core/events.hpp"
#include "bt/core/types.hpp"

#include <optional>
#include <unordered_map>
#include <vector>

namespace bt {

struct Position {
    Quantity quantity{0.0};
    Price avg_cost{0.0};
    Price last_price{0.0};
    double realized_pnl{0.0};

    double market_value() const noexcept { return quantity * last_price; }
    double unrealized_pnl() const noexcept {
        if (quantity > 0.0) return (last_price - avg_cost) * quantity;
        if (quantity < 0.0) return (avg_cost - last_price) * (-quantity);
        return 0.0;
    }
};

struct TradeRecord {
    Timestamp timestamp{0};
    OrderId order_id{0};
    SymbolId symbol_id{kInvalidSymbolId};
    Side side{Side::Buy};
    Quantity quantity{0.0};
    Price price{0.0};
    double commission{0.0};
    double fee{0.0};
    double slippage_cost{0.0};
    double realized_pnl{0.0};
    bool is_closing{false};
    double cash_after{0.0};
};

struct EquityPoint {
    Timestamp timestamp{0};
    double cash{0.0};
    double positions_value{0.0};
    double total_equity{0.0};
    double realized_pnl{0.0};
    double unrealized_pnl{0.0};
    double drawdown{0.0};
    double drawdown_pct{0.0};
};

class Portfolio {
public:
    explicit Portfolio(double initial_cash = 100000.0, double max_allocation_per_symbol = 0.95);

    void on_market_bar(const BarData& bar);
    void on_fill(const FillEvent& fill);
    void record_equity(Timestamp ts);

    /// Converts a SignalEvent into a sized Market OrderEvent (or nullopt if no change needed).
    std::optional<OrderEvent> generate_order(const SignalEvent& signal, OrderId next_order_id) const;

    double initial_cash() const noexcept { return initial_cash_; }
    double cash() const noexcept { return cash_; }
    double total_equity() const noexcept;
    double total_realized_pnl() const noexcept;
    double total_unrealized_pnl() const noexcept;
    double total_commission() const noexcept { return total_commission_; }
    double total_fees() const noexcept { return total_fees_; }
    double total_slippage() const noexcept { return total_slippage_; }
    double total_turnover() const noexcept { return total_turnover_; }

    const Position* get_position(SymbolId sym) const;
    const std::unordered_map<SymbolId, Position>& positions() const noexcept { return positions_; }
    const std::vector<TradeRecord>& trades() const noexcept { return trades_; }
    const std::vector<EquityPoint>& equity_curve() const noexcept { return equity_curve_; }

private:
    double initial_cash_;
    double cash_;
    double max_allocation_per_symbol_;
    double peak_equity_;
    double total_commission_{0.0};
    double total_fees_{0.0};
    double total_slippage_{0.0};
    double total_turnover_{0.0};

    std::unordered_map<SymbolId, Position> positions_;
    std::vector<TradeRecord> trades_;
    std::vector<EquityPoint> equity_curve_;
};

} // namespace bt
