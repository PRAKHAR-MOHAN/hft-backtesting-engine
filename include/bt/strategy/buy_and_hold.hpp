#pragma once

#include "bt/strategy/strategy.hpp"

#include <unordered_set>

namespace bt {

/// Benchmark strategy: buys on the first bar for each symbol and holds.
class BuyAndHoldStrategy final : public IStrategy {
public:
    std::string name() const override { return "buy_and_hold"; }

    std::vector<SignalEvent> on_market(const MarketEvent& event) override {
        const SymbolId sym = event.symbol_id();
        if (entered_.contains(sym)) {
            return {};
        }
        entered_.insert(sym);
        return {SignalEvent{event.timestamp(), sym, SignalDirection::Long, 1.0}};
    }

private:
    std::unordered_set<SymbolId> entered_;
};

} // namespace bt
