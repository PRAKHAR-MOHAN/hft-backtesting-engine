#include "bt/portfolio/portfolio.hpp"

#include <algorithm>
#include <cmath>

namespace bt {

Portfolio::Portfolio(double initial_cash, double max_allocation_per_symbol)
    : initial_cash_(initial_cash),
      cash_(initial_cash),
      max_allocation_per_symbol_(std::clamp(max_allocation_per_symbol, 0.0, 1.0)),
      peak_equity_(initial_cash) {}

void Portfolio::on_market_bar(const BarData& bar) {
    auto& pos = positions_[bar.symbol_id];
    pos.last_price = bar.close;
}

void Portfolio::on_fill(const FillEvent& fill) {
    if (fill.fill_qty <= 0.0) {
        return;
    }

    auto& pos = positions_[fill.symbol_id];
    pos.last_price = fill.fill_price;

    const double signed_fill = (fill.side == Side::Buy) ? fill.fill_qty : -fill.fill_qty;
    const double cash_flow = (fill.side == Side::Buy ? -1.0 : 1.0) * fill.fill_qty * fill.fill_price;
    cash_ += cash_flow - fill.commission - fill.fee;

    total_commission_ += fill.commission;
    total_fees_ += fill.fee;
    total_slippage_ += fill.slippage_cost;
    total_turnover_ += fill.fill_qty * fill.fill_price;

    double trade_realized = 0.0;
    bool is_closing = false;

    const double old_qty = pos.quantity;
    if (std::abs(old_qty) < 1e-12) {
        pos.quantity = signed_fill;
        pos.avg_cost = fill.fill_price;
    } else if ((old_qty > 0.0 && signed_fill > 0.0) || (old_qty < 0.0 && signed_fill < 0.0)) {
        const double total_abs = std::abs(old_qty) + fill.fill_qty;
        pos.avg_cost = (std::abs(old_qty) * pos.avg_cost + fill.fill_qty * fill.fill_price) / total_abs;
        pos.quantity = old_qty + signed_fill;
    } else {
        is_closing = true;
        const double closed_qty = std::min(std::abs(old_qty), fill.fill_qty);
        const double gross = (old_qty > 0.0)
                                 ? (fill.fill_price - pos.avg_cost) * closed_qty
                                 : (pos.avg_cost - fill.fill_price) * closed_qty;
        trade_realized = gross - fill.commission - fill.fee;
        pos.realized_pnl += gross;
        pos.quantity = old_qty + signed_fill;
        if (std::abs(pos.quantity) < 1e-12) {
            pos.quantity = 0.0;
            pos.avg_cost = 0.0;
        } else if ((old_qty > 0.0 && pos.quantity < 0.0) || (old_qty < 0.0 && pos.quantity > 0.0)) {
            pos.avg_cost = fill.fill_price;
        }
    }

    trades_.push_back(TradeRecord{
        fill.timestamp,
        fill.order_id,
        fill.symbol_id,
        fill.side,
        fill.fill_qty,
        fill.fill_price,
        fill.commission,
        fill.fee,
        fill.slippage_cost,
        trade_realized,
        is_closing,
        cash_,
    });
}

void Portfolio::record_equity(Timestamp ts) {
    double pos_val = 0.0;
    double realized = 0.0;
    double unrealized = 0.0;
    for (const auto& [sym, pos] : positions_) {
        pos_val += pos.market_value();
        realized += pos.realized_pnl;
        unrealized += pos.unrealized_pnl();
    }
    const double eq = cash_ + pos_val;
    peak_equity_ = std::max(peak_equity_, eq);
    const double dd = peak_equity_ - eq;
    const double dd_pct = (peak_equity_ > 0.0) ? (dd / peak_equity_) : 0.0;

    EquityPoint pt{ts, cash_, pos_val, eq, realized, unrealized, dd, dd_pct};
    if (!equity_curve_.empty() && equity_curve_.back().timestamp == ts) {
        equity_curve_.back() = pt;
    } else {
        equity_curve_.push_back(pt);
    }
}

std::optional<OrderEvent> Portfolio::generate_order(const SignalEvent& signal, OrderId next_order_id) const {
    const Position* pos = get_position(signal.symbol_id);
    const Price ref_price = (pos != nullptr) ? pos->last_price : 0.0;
    if (ref_price <= 0.0) {
        return std::nullopt;
    }

    const double current_qty = (pos != nullptr) ? pos->quantity : 0.0;
    const double equity = std::max(0.0, total_equity());
    const double clamped_strength = std::clamp(signal.strength, 0.0, 1.0);
    const double target_notional = equity * max_allocation_per_symbol_ * clamped_strength;

    double target_qty = 0.0;
    if (signal.direction == SignalDirection::Long) {
        target_qty = std::floor(target_notional / ref_price);
    } else if (signal.direction == SignalDirection::Short) {
        target_qty = -std::floor(target_notional / ref_price);
    }

    const double delta = target_qty - current_qty;
    if (std::abs(delta) < 1.0) {
        return std::nullopt;
    }

    OrderEvent ord;
    ord.timestamp = signal.timestamp;
    ord.active_at = signal.timestamp;
    ord.order_id = next_order_id;
    ord.symbol_id = signal.symbol_id;
    ord.side = (delta > 0.0) ? Side::Buy : Side::Sell;
    ord.type = OrderType::Market;
    ord.quantity = std::abs(delta);
    return ord;
}

double Portfolio::total_equity() const noexcept {
    double pos_val = 0.0;
    for (const auto& [sym, pos] : positions_) {
        pos_val += pos.market_value();
    }
    return cash_ + pos_val;
}

double Portfolio::total_realized_pnl() const noexcept {
    double sum = 0.0;
    for (const auto& [sym, pos] : positions_) {
        sum += pos.realized_pnl;
    }
    return sum;
}

double Portfolio::total_unrealized_pnl() const noexcept {
    double sum = 0.0;
    for (const auto& [sym, pos] : positions_) {
        sum += pos.unrealized_pnl();
    }
    return sum;
}

const Position* Portfolio::get_position(SymbolId sym) const {
    auto it = positions_.find(sym);
    return (it != positions_.end()) ? &it->second : nullptr;
}

} // namespace bt
