#pragma once

#include <optional>

#include "scan_time.h"

// How long without a valid frame before the other unit counts as absent (FIRMWARE_PLAN.md §6).
constexpr Micros kStateTimeout = std::chrono::milliseconds{50};       // unit B, as seen by unit A
constexpr Micros kHeartbeatTimeout = std::chrono::milliseconds{100};  // unit A, as seen by unit B

// Whether the other unit is there: a valid frame arrived less than `timeout` ago.
class LinkPresence {
public:
    explicit LinkPresence(Micros timeout) : timeout_(timeout) {}

    void frameReceived(Micros now) { lastFrame_ = now; }

    bool present(Micros now) const { return lastFrame_ && now - *lastFrame_ < timeout_; }

    // When the last valid frame arrived; nothing before the first one.
    std::optional<Micros> lastFrameAt() const { return lastFrame_; }

private:
    Micros timeout_;
    std::optional<Micros> lastFrame_;
};
