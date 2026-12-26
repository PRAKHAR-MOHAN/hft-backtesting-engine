#pragma once

#include "bt/strategy/strategy.hpp"

#include <deque>
#include <unordered_map>

namespace bt {

/// Moving Average Crossover: Long when fast SMA > slow SMA, Flat otherwise.
class MovingAverageCrossoverStrategy final : public IStrategy {
public:
    MovingAverageCrossoverStrategy(std::size_t fast_window = 10, std::size_t slow_window = 30)
        : fast_window_(fast_window > 0 ? fast_window : 1),
          slow_window_(slow_window > fast_window_ ? slow_window : fast_window_ + 1) {}

    std::string name() const override { return "ma_crossover"; }

    std::vector<SignalEvent> on_market(const MarketEvent& event) override {
        if (!event.is_bar()) return {};
        const BarData& bar = event.as_bar();
        auto& st = state_[bar.symbol_id];

        st.fast_q.push_back(bar.close);
        st.fast_sum += bar.close;
        if (st.fast_q.size() > fast_window_) {
            st.fast_sum -= st.fast_q.front();
            st.fast_q.pop_front();
        }

        st.slow_q.push_back(bar.close);
        st.slow_sum += bar.close;
        if (st.slow_q.size() > slow_window_) {
            st.slow_sum -= st.slow_q.front();
            st.slow_q.pop_front();
        }

        if (st.slow_q.size() < slow_window_) {
            return {};
        }

        const double fast_ma = st.fast_sum / static_cast<double>(fast_window_);
        const double slow_ma = st.slow_sum / static_cast<double>(slow_window_);
        const SignalDirection desired = (fast_ma > slow_ma) ? SignalDirection::Long : SignalDirection::Flat;

        if (desired != st.last_dir) {
            st.last_dir = desired;
            return {SignalEvent{bar.timestamp, bar.symbol_id, desired, 1.0}};
        }
        return {};
    }

private:
    struct SymbolState {
        std::deque<double> fast_q;
        std::deque<double> slow_q;
        double fast_sum{0.0};
        double slow_sum{0.0};
        SignalDirection last_dir{SignalDirection::Flat};
    };

    std::size_t fast_window_;
    std::size_t slow_window_;
    std::unordered_map<SymbolId, SymbolState> state_;
};

} // namespace bt
