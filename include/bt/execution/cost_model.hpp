#pragma once

#include "bt/core/types.hpp"

#include <algorithm>

namespace bt {

struct CostConfig {
    double commission_per_share{0.0};
    double commission_rate{0.0};   // Fraction of notional (e.g., 0.001 = 10 bps)
    double min_commission{0.0};
    double exchange_fee_rate{0.0}; // Fraction of notional
    double spread_bps{0.0};        // Full bid-ask spread in basis points (1 bp = 0.0001)
};

struct CostBreakdown {
    double half_spread_per_unit{0.0};
    double commission{0.0};
    double fee{0.0};
};

inline CostBreakdown compute_transaction_costs(const CostConfig& cfg, Price ref_price, Quantity qty) {
    CostBreakdown out;
    out.half_spread_per_unit = ref_price * (std::max(0.0, cfg.spread_bps) * 0.5 * 1e-4);
    const double notional = ref_price * qty;
    const double raw_comm = qty * std::max(0.0, cfg.commission_per_share) +
                            notional * std::max(0.0, cfg.commission_rate);
    out.commission = (qty > 0.0 && (raw_comm > 0.0 || cfg.min_commission > 0.0))
                         ? std::max(cfg.min_commission, raw_comm)
                         : 0.0;
    out.fee = notional * std::max(0.0, cfg.exchange_fee_rate);
    return out;
}

} // namespace bt
