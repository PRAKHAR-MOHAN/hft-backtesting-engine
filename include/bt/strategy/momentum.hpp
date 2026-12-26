#pragma once

#include "bt/strategy/strategy.hpp"

#include <deque>
#include <unordered_map>

namespace bt {

/// Time-Series Momentum: Long when lookback return > threshold, Short when < -threshold, else Flat.
class MomentumStrategy final : public IStrategy {
public:
    MomentumStrategy(std::size_t lookback = 20, double threshold = 0.01)
        : lookback_(lookback > 0 ? lookback : 1), threshold_(threshold) {}

    std::string name() const override { return "momentum"; }

    std::vector<SignalEvent> on_market(const MarketEvent& event) override {
        if (!event.is_bar()) return {};
        const BarData& bar = event.as_bar();
        auto& st = state_[bar.symbol_id];

        st.history.push_back(bar.close);
        if (st.history.size() <= lookback_) {
            return {};
        }

        const double past = st.history.front();
        st.history.pop_front();
        if (past <= 0.0) {
            return {};
        }

        const double ret = (bar.close - past) / past;
        SignalDirection desired = SignalDirection::Flat;
        if (ret > threshold_) {
            desired = SignalDirection::Long;
        } else if (ret < -threshold_) {
            desired = SignalDirection::Short;
        }

        if (desired != st.last_dir) {
            st.last_dir = desired;
            return {SignalEvent{bar.timestamp, bar.symbol_id, desired, 1.0}};
        }
        return {};
    }

private:
    struct SymbolState {
        std::deque<double> history;
        SignalDirection last_dir{SignalDirection::Flat};
    };

    std::size_t lookback_;
    double threshold_;
    std::unordered_map<SymbolId, SymbolState> state_;
};

} // namespace bt
