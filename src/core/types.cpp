#include "bt/core/types.hpp"

#include <charconv>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace bt {

namespace {

// Civil-from-days / days-from-civil (Howard Hinnant's algorithm, epoch 1970-01-01)
constexpr std::int64_t days_from_civil(std::int64_t y, unsigned m, unsigned d) noexcept {
    y -= (m <= 2);
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

constexpr void civil_from_days(std::int64_t z, int& y, unsigned& m, unsigned& d) noexcept {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + static_cast<int>(era * 400);
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y += (m <= 2);
}

int parse_uint(std::string_view sv) {
    int val = 0;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
        throw std::invalid_argument("Invalid integer in timestamp: " + std::string(sv));
    }
    return val;
}

} // namespace

Timestamp parse_timestamp_ns(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) text.remove_suffix(1);

    if (text.empty()) {
        throw std::invalid_argument("Empty timestamp string");
    }

    // Check if pure integer (epoch seconds if < 1e12, else nanoseconds)
    bool all_digits = true;
    for (std::size_t i = (text.front() == '-' ? 1 : 0); i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            all_digits = false;
            break;
        }
    }
    if (all_digits) {
        std::int64_t raw = 0;
        auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), raw);
        if (ec != std::errc{} || ptr != text.data() + text.size()) {
            throw std::invalid_argument("Invalid numeric timestamp: " + std::string(text));
        }
        if (raw > -100000000000LL && raw < 100000000000LL) {
            return raw * 1'000'000'000LL;
        }
        return raw;
    }

    // Expect YYYY-MM-DD[T| HH:MM:SS[Z]]
    if (text.size() < 10 || text[4] != '-' || text[7] != '-') {
        throw std::invalid_argument("Invalid ISO8601 timestamp: " + std::string(text));
    }
    const int year = parse_uint(text.substr(0, 4));
    const unsigned month = static_cast<unsigned>(parse_uint(text.substr(5, 2)));
    const unsigned day = static_cast<unsigned>(parse_uint(text.substr(8, 2)));

    int hour = 0, minute = 0, second = 0;
    if (text.size() > 10) {
        if (text[10] != 'T' && text[10] != ' ') {
            throw std::invalid_argument("Invalid ISO8601 separator: " + std::string(text));
        }
        if (text.size() < 19 || text[13] != ':' || text[16] != ':') {
            throw std::invalid_argument("Invalid ISO8601 time: " + std::string(text));
        }
        hour = parse_uint(text.substr(11, 2));
        minute = parse_uint(text.substr(14, 2));
        second = parse_uint(text.substr(17, 2));
    }

    const std::int64_t days = days_from_civil(year, month, day);
    const std::int64_t total_sec = days * 86400LL + hour * 3600LL + minute * 60LL + second;
    return total_sec * 1'000'000'000LL;
}

std::string format_timestamp(Timestamp ts) {
    constexpr std::int64_t kNsPerSec = 1'000'000'000LL;
    std::int64_t total_sec = ts / kNsPerSec;
    std::int64_t days = total_sec / 86400LL;
    std::int64_t rem = total_sec % 86400LL;
    if (rem < 0) {
        rem += 86400LL;
        --days;
    }
    int year = 0;
    unsigned month = 0, day = 0;
    civil_from_days(days, year, month, day);

    char buf[32];
    if (rem == 0) {
        std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u", year, month, day);
    } else {
        const int hour = static_cast<int>(rem / 3600);
        const int min = static_cast<int>((rem % 3600) / 60);
        const int sec = static_cast<int>(rem % 60);
        std::snprintf(buf, sizeof(buf), "%04d-%02u-%02uT%02d:%02d:%02dZ", year, month, day, hour, min, sec);
    }
    return std::string(buf);
}

SymbolId SymbolRegistry::get_or_register(std::string_view symbol) {
    std::string key(symbol);
    auto it = name_to_id_.find(key);
    if (it != name_to_id_.end()) {
        return it->second;
    }
    const SymbolId id = static_cast<SymbolId>(id_to_name_.size());
    id_to_name_.push_back(key);
    name_to_id_.emplace(std::move(key), id);
    return id;
}

SymbolId SymbolRegistry::find(std::string_view symbol) const {
    auto it = name_to_id_.find(std::string(symbol));
    return (it != name_to_id_.end()) ? it->second : kInvalidSymbolId;
}

const std::string& SymbolRegistry::name(SymbolId id) const {
    if (id >= id_to_name_.size()) {
        throw std::out_of_range("Invalid SymbolId");
    }
    return id_to_name_[id];
}

} // namespace bt
