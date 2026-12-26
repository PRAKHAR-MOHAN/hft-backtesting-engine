#pragma once

#include "bt/core/types.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace bt {

/// Computes adverse price impact (non-negative) per unit filled.
class ISlippageModel {
public:
    virtual ~ISlippageModel() = default;
    virtual double compute_slippage(Price ref_price, Quantity fill_qty, Quantity bar_volume) const = 0;
};

/// Constant dollar/point slippage per share (e.g., $0.01).
class FixedSlippage final : public ISlippageModel {
public:
    explicit FixedSlippage(double amount_per_share = 0.0) : amount_(std::max(0.0, amount_per_share)) {}
    double compute_slippage(Price /*ref_price*/, Quantity /*fill_qty*/, Quantity /*bar_volume*/) const override {
        return amount_;
    }
private:
    double amount_;
};

/// Percentage of reference price (e.g., 0.0005 = 5 bps).
class PercentageSlippage final : public ISlippageModel {
public:
    explicit PercentageSlippage(double rate = 0.0) : rate_(std::max(0.0, rate)) {}
    double compute_slippage(Price ref_price, Quantity /*fill_qty*/, Quantity /*bar_volume*/) const override {
        return ref_price * rate_;
    }
private:
    double rate_;
};

/// Square-root market impact model: ref_price * impact_coeff * sqrt(fill_qty / bar_volume).
class VolumeBasedSlippage final : public ISlippageModel {
public:
    explicit VolumeBasedSlippage(double impact_coeff = 0.1, double max_rate = 0.05)
        : impact_coeff_(std::max(0.0, impact_coeff)), max_rate_(std::max(0.0, max_rate)) {}

    double compute_slippage(Price ref_price, Quantity fill_qty, Quantity bar_volume) const override {
        if (bar_volume <= 0.0 || fill_qty <= 0.0) {
            return ref_price * max_rate_;
        }
        const double participation = std::min(1.0, fill_qty / bar_volume);
        const double rate = std::min(max_rate_, impact_coeff_ * std::sqrt(participation));
        return ref_price * rate;
    }
private:
    double impact_coeff_;
    double max_rate_;
};

} // namespace bt
