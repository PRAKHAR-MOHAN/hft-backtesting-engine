#pragma once

#include "bt/core/events.hpp"

#include <queue>
#include <vector>

namespace bt {

struct EventComparator {
    bool operator()(const Event& lhs, const Event& rhs) const noexcept {
        if (lhs.timestamp != rhs.timestamp) {
            return lhs.timestamp > rhs.timestamp; // Min-heap: earliest timestamp first
        }
        return lhs.seq > rhs.seq; // Deterministic FIFO tie-breaker
    }
};

/// Deterministic priority queue ordering events by (timestamp, sequence_id).
class EventQueue {
public:
    void push(Timestamp ts, EventPayload payload) {
        queue_.push(Event{ts, next_seq_++, std::move(payload)});
    }

    Event pop() {
        Event top = std::move(const_cast<Event&>(queue_.top()));
        queue_.pop();
        return top;
    }

    const Event& peek() const { return queue_.top(); }
    bool empty() const noexcept { return queue_.empty(); }
    std::size_t size() const noexcept { return queue_.size(); }

    void clear() {
        while (!queue_.empty()) {
            queue_.pop();
        }
        next_seq_ = 0;
    }

private:
    std::priority_queue<Event, std::vector<Event>, EventComparator> queue_;
    SequenceId next_seq_{0};
};

} // namespace bt
