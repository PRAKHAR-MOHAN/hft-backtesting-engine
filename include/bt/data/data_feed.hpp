#pragma once

#include "bt/core/events.hpp"
#include "bt/core/types.hpp"

#include <optional>
#include <queue>
#include <string>
#include <vector>

namespace bt {

/// Abstract market data feed interface (supports bar feeds today and tick feeds later).
class IDataFeed {
public:
    virtual ~IDataFeed() = default;
    virtual bool has_next() const = 0;
    virtual MarketEvent next() = 0;
    virtual void reset() = 0;
    virtual std::size_t total_events() const = 0;
};

/// Replays historical OHLCV CSV files across multiple symbols in strict timestamp order.
class CSVBarFeed : public IDataFeed {
public:
    explicit CSVBarFeed(SymbolRegistry& registry,
                        std::optional<Timestamp> start_ts = std::nullopt,
                        std::optional<Timestamp> end_ts = std::nullopt);

    /// Loads a CSV file for a specific symbol (expected columns: date/timestamp,open,high,low,close,volume).
    void load_csv(const std::string& symbol, const std::string& file_path);

    bool has_next() const override;
    MarketEvent next() override;
    void reset() override;
    std::size_t total_events() const override { return total_bars_; }

private:
    struct StreamCursor {
        std::size_t stream_idx{0};
        std::size_t bar_idx{0};
        Timestamp timestamp{0};
        SymbolId symbol_id{kInvalidSymbolId};

        bool operator>(const StreamCursor& other) const noexcept {
            if (timestamp != other.timestamp) {
                return timestamp > other.timestamp;
            }
            return symbol_id > other.symbol_id;
        }
    };

    SymbolRegistry& registry_;
    std::optional<Timestamp> start_ts_;
    std::optional<Timestamp> end_ts_;
    std::vector<std::vector<BarData>> streams_;
    std::priority_queue<StreamCursor, std::vector<StreamCursor>, std::greater<StreamCursor>> heap_;
    std::size_t total_bars_{0};
};

} // namespace bt
