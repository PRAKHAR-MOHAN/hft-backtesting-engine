#pragma once

#include "bt/core/events.hpp"
#include "bt/core/types.hpp"
#include "bt/execution/cost_model.hpp"
#include "bt/execution/slippage.hpp"

#include <memory>
#include <unordered_map>
#include <vector>

namespace bt {

struct ExecutionConfig {
    Timestamp latency_ns{0};
    double max_participation_rate{1.0}; // Max fraction of bar volume fillable per bar (0..1]
    CostConfig costs{};
};

/// Simulates order matching, partial fills, latency, slippage, spread, and fees.
class ExecutionSimulator {
public:
    ExecutionSimulator(ExecutionConfig config, std::shared_ptr<ISlippageModel> slippage_model);

    /// Enqueues an order; enforces active_at = max(order.active_at, order.timestamp + latency_ns).
    void submit_order(OrderEvent order);

    /// Processes a new market bar and returns any fills generated on this bar.
    /// Strict causality: orders created at or after bar.timestamp cannot fill on this bar.
    std::vector<FillEvent> on_bar(const BarData& bar);

    std::size_t pending_order_count() const;

private:
    struct PendingOrder {
        OrderEvent order;
        Quantity remaining_qty{0.0};
    };

    ExecutionConfig config_;
    std::shared_ptr<ISlippageModel> slippage_;
    std::unordered_map<SymbolId, std::vector<PendingOrder>> book_;
};

} // namespace bt
