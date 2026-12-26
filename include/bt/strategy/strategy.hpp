#pragma once

#include "bt/core/events.hpp"

#include <string>
#include <vector>

namespace bt {

/// Common interface for all trading strategies.
class IStrategy {
public:
    virtual ~IStrategy() = default;
    virtual std::string name() const = 0;
    virtual std::vector<SignalEvent> on_market(const MarketEvent& event) = 0;
};

} // namespace bt
