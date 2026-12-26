#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bt {

/// Nanoseconds since Unix epoch (1970-01-01T00:00:00Z).
using Timestamp = std::int64_t;
using SymbolId = std::uint32_t;
using OrderId = std::uint64_t;
using SequenceId = std::uint64_t;
using Price = double;
using Quantity = double;

inline constexpr SymbolId kInvalidSymbolId = UINT32_MAX;

enum class Side : std::uint8_t {
    Buy = 0,
    Sell = 1
};

enum class OrderType : std::uint8_t {
    Market = 0,
    Limit = 1,
    Stop = 2
};

enum class SignalDirection : std::uint8_t {
    Flat = 0,
    Long = 1,
    Short = 2
};

/// Parses YYYY-MM-DD, YYYY-MM-DDTHH:MM:SS, or integer nanoseconds/seconds.
Timestamp parse_timestamp_ns(std::string_view text);

/// Formats a nanosecond timestamp as YYYY-MM-DD or YYYY-MM-DDTHH:MM:SSZ.
std::string format_timestamp(Timestamp ts);

/// Deterministic bidirectional mapping between ticker strings and compact SymbolIds.
class SymbolRegistry {
public:
    SymbolId get_or_register(std::string_view symbol);
    SymbolId find(std::string_view symbol) const;
    const std::string& name(SymbolId id) const;
    std::size_t size() const noexcept { return id_to_name_.size(); }

private:
    std::vector<std::string> id_to_name_;
    std::unordered_map<std::string, SymbolId> name_to_id_;
};

} // namespace bt
