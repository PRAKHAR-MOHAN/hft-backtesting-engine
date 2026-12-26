#pragma once

#include "bt/strategy/strategy.hpp"

#include <cmath>
#include <deque>
#include <unordered_map>

namespace bt {

/// Bollinger Z-Score Mean Reversion: Long when z < -entry_z, Short when z > entry_z, Flat when |z| <= exit_z.
class MeanReversionStrategy final : public IStrategy {
public:
    MeanReversionStrategy(std::size_t window = 20, double entry_z = 1.5, double exit_z = 0.25)
        : window_(window > 1 ? window : 2), entry_z_(entry_z), exit_z_(exit_z) {}

    std::string name() const override { return "mean_reversion"; }

    std::vector<SignalEvent> on_market(const MarketEvent& event) override {
        if (!event.is_bar()) return {};
        const BarData& bar = event.as_bar();
        auto& st = state_[bar.symbol_id];

        st.prices.push_back(bar.close);
        st.sum += bar.close;
        st.sum_sq += bar.close * bar.close;
        if (st.prices.size() > window_) {
            const double old = st.prices.front();
            st.sum -= old;
            st.sum_sq -= old * old;
            st.prices.pop_front();
        }

        if (st.prices.size() < window_) {
            return {};
        }

        const double n = static_cast<double>(window_);
        const double mean = st.sum / n;
        const double var = std::max(0.0, (st.sum_sq / n) - (mean * mean));
        const double sd = std::sqrt(var);
        if (sd < 1e-12) {
            return {};
        }

        const double z = (bar.close - mean) / sd;
        SignalDirection desired = st.last_dir;
        if (z < -entry_z_) {
            desired = SignalDirection::Long;
        } else if (z > entry_z_) {
            desired = SignalDirection::Short;
        } else if (std::abs(z) <= exit_z_) {
            desired = SignalDirection::Flat;
        }

        if (desired != st.last_dir) {
            st.last_dir = desired;
            return {SignalEvent{bar.timestamp, bar.symbol_id, desired, 1.0}};
        }
        return {};
    }

private:
    struct SymbolState {
        std::deque<double> prices;
        double sum{0.0};
        double sum_sq{0.0};
        SignalDirection last_dir{SignalDirection::Flat};
    };

    std::size_t window_;
    double entry_z_;
    double exit_z_;
    std::unordered_map<SymbolId, SymbolState> state_;
};

} // namespace bt
