#include "bt/execution/simulator.hpp"

#include <algorithm>
#include <utility>

namespace bt {

ExecutionSimulator::ExecutionSimulator(ExecutionConfig config, std::shared_ptr<ISlippageModel> slippage_model)
    : config_(std::move(config)),
      slippage_(slippage_model ? std::move(slippage_model) : std::make_shared<FixedSlippage>(0.0)) {}

void ExecutionSimulator::submit_order(OrderEvent order) {
    if (order.quantity <= 0.0) {
        return;
    }
    const Timestamp min_active = order.timestamp + std::max<Timestamp>(0, config_.latency_ns);
    if (order.active_at < min_active) {
        order.active_at = min_active;
    }
    const SymbolId sym = order.symbol_id;
    const Quantity qty = order.quantity;
    book_[sym].push_back(PendingOrder{std::move(order), qty});
}

std::vector<FillEvent> ExecutionSimulator::on_bar(const BarData& bar) {
    std::vector<FillEvent> fills;
    auto it = book_.find(bar.symbol_id);
    if (it == book_.end() || it->second.empty()) {
        return fills;
    }

    auto& orders = it->second;
    std::vector<PendingOrder> remaining_orders;
    remaining_orders.reserve(orders.size());

    const double max_rate = std::clamp(config_.max_participation_rate, 0.0, 1.0);
    Quantity available_vol = bar.volume * max_rate;

    for (auto& pending : orders) {
        const OrderEvent& ord = pending.order;

        // Strict no-look-ahead: order must be created strictly before this bar, and latency elapsed.
        if (bar.timestamp <= ord.timestamp || bar.timestamp < ord.active_at) {
            remaining_orders.push_back(std::move(pending));
            continue;
        }

        bool triggered = false;
        Price ref_price = bar.open;

        switch (ord.type) {
            case OrderType::Market:
                triggered = true;
                ref_price = bar.open;
                break;

            case OrderType::Limit:
                if (ord.side == Side::Buy) {
                    if (bar.low <= ord.limit_price) {
                        triggered = true;
                        ref_price = std::min(bar.open, ord.limit_price);
                    }
                } else {
                    if (bar.high >= ord.limit_price) {
                        triggered = true;
                        ref_price = std::max(bar.open, ord.limit_price);
                    }
                }
                break;

            case OrderType::Stop:
                if (ord.side == Side::Buy) {
                    if (bar.high >= ord.stop_price) {
                        triggered = true;
                        ref_price = std::max(bar.open, ord.stop_price);
                    }
                } else {
                    if (bar.low <= ord.stop_price) {
                        triggered = true;
                        ref_price = std::min(bar.open, ord.stop_price);
                    }
                }
                break;
        }

        if (!triggered || available_vol <= 0.0) {
            remaining_orders.push_back(std::move(pending));
            continue;
        }

        const Quantity fill_qty = std::min(pending.remaining_qty, available_vol);
        available_vol -= fill_qty;
        pending.remaining_qty -= fill_qty;

        const CostBreakdown costs = compute_transaction_costs(config_.costs, ref_price, fill_qty);
        const double slip = slippage_->compute_slippage(ref_price, fill_qty, bar.volume);

        // Adverse spread + slippage
        const double sign = (ord.side == Side::Buy) ? 1.0 : -1.0;
        Price fill_price = ref_price + sign * (costs.half_spread_per_unit + slip);

        // Limit orders cannot fill worse than limit price
        if (ord.type == OrderType::Limit) {
            if (ord.side == Side::Buy) {
                fill_price = std::min(fill_price, ord.limit_price);
            } else {
                fill_price = std::max(fill_price, ord.limit_price);
            }
        }

        FillEvent fill;
        fill.timestamp = bar.timestamp;
        fill.order_id = ord.order_id;
        fill.symbol_id = ord.symbol_id;
        fill.side = ord.side;
        fill.fill_qty = fill_qty;
        fill.fill_price = fill_price;
        fill.commission = costs.commission;
        fill.fee = costs.fee;
        fill.slippage_cost = slip * fill_qty;
        fills.push_back(fill);

        if (pending.remaining_qty > 1e-9) {
            remaining_orders.push_back(std::move(pending));
        }
    }

    orders = std::move(remaining_orders);
    return fills;
}

std::size_t ExecutionSimulator::pending_order_count() const {
    std::size_t total = 0;
    for (const auto& [sym, vec] : book_) {
        total += vec.size();
    }
    return total;
}

} // namespace bt
