#include "bt/data/data_feed.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace bt {

namespace {

std::string trim_copy(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return std::string(sv);
}

std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> fields;
    std::stringstream ss(line);
    std::string item;
    while (std::getline(ss, item, ',')) {
        fields.push_back(trim_copy(item));
    }
    return fields;
}

} // namespace

CSVBarFeed::CSVBarFeed(SymbolRegistry& registry,
                       std::optional<Timestamp> start_ts,
                       std::optional<Timestamp> end_ts)
    : registry_(registry), start_ts_(start_ts), end_ts_(end_ts) {}

void CSVBarFeed::load_csv(const std::string& symbol, const std::string& file_path) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open CSV file: " + file_path);
    }

    const SymbolId sym_id = registry_.get_or_register(symbol);
    std::vector<BarData> bars;

    std::string line;
    bool header_parsed = false;
    int col_date = 0, col_open = 1, col_high = 2, col_low = 3, col_close = 4, col_vol = 5;

    while (std::getline(file, line)) {
        if (trim_copy(line).empty()) {
            continue;
        }
        auto cols = split_csv_line(line);
        if (!header_parsed) {
            header_parsed = true;
            // Detect header row if first column is non-numeric text like "date" or "timestamp"
            std::string first_lower = cols[0];
            std::transform(first_lower.begin(), first_lower.end(), first_lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (first_lower == "date" || first_lower == "timestamp" || first_lower == "time") {
                for (int i = 0; i < static_cast<int>(cols.size()); ++i) {
                    std::string h = cols[i];
                    std::transform(h.begin(), h.end(), h.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    if (h == "date" || h == "timestamp" || h == "time") col_date = i;
                    else if (h == "open") col_open = i;
                    else if (h == "high") col_high = i;
                    else if (h == "low") col_low = i;
                    else if (h == "close") col_close = i;
                    else if (h == "volume" || h == "vol") col_vol = i;
                }
                continue;
            }
        }

        const int max_col = std::max({col_date, col_open, col_high, col_low, col_close, col_vol});
        if (static_cast<int>(cols.size()) <= max_col) {
            throw std::runtime_error("Malformed CSV row in " + file_path + ": " + line);
        }

        BarData bar;
        bar.timestamp = parse_timestamp_ns(cols[col_date]);
        if (start_ts_.has_value() && bar.timestamp < *start_ts_) continue;
        if (end_ts_.has_value() && bar.timestamp > *end_ts_) continue;

        bar.symbol_id = sym_id;
        bar.open = std::stod(cols[col_open]);
        bar.high = std::stod(cols[col_high]);
        bar.low = std::stod(cols[col_low]);
        bar.close = std::stod(cols[col_close]);
        bar.volume = std::stod(cols[col_vol]);

        if (bar.high < bar.low || bar.volume < 0.0) {
            throw std::runtime_error("Invalid OHLCV values in " + file_path + " at " + cols[col_date]);
        }

        bars.push_back(bar);
    }

    std::stable_sort(bars.begin(), bars.end(), [](const BarData& a, const BarData& b) {
        return a.timestamp < b.timestamp;
    });

    if (!bars.empty()) {
        const std::size_t idx = streams_.size();
        total_bars_ += bars.size();
        heap_.push(StreamCursor{idx, 0, bars[0].timestamp, bars[0].symbol_id});
        streams_.push_back(std::move(bars));
    }
}

bool CSVBarFeed::has_next() const {
    return !heap_.empty();
}

MarketEvent CSVBarFeed::next() {
    if (heap_.empty()) {
        throw std::out_of_range("CSVBarFeed::next() called when feed is empty");
    }
    const StreamCursor cur = heap_.top();
    heap_.pop();

    const BarData& bar = streams_[cur.stream_idx][cur.bar_idx];
    const std::size_t next_idx = cur.bar_idx + 1;
    if (next_idx < streams_[cur.stream_idx].size()) {
        const BarData& next_bar = streams_[cur.stream_idx][next_idx];
        heap_.push(StreamCursor{cur.stream_idx, next_idx, next_bar.timestamp, next_bar.symbol_id});
    }

    return MarketEvent{bar};
}

void CSVBarFeed::reset() {
    while (!heap_.empty()) {
        heap_.pop();
    }
    for (std::size_t i = 0; i < streams_.size(); ++i) {
        if (!streams_[i].empty()) {
            heap_.push(StreamCursor{i, 0, streams_[i][0].timestamp, streams_[i][0].symbol_id});
        }
    }
}

} // namespace bt
