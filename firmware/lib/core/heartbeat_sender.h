#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "link_frame.h"
#include "link_messages.h"
#include "scan_time.h"

// Unit A sends a heartbeat every 20 ms; unit B counts unit A as absent after 100 ms without one
// (kHeartbeatTimeout, docs/link.md).
constexpr Micros kHeartbeatInterval = std::chrono::milliseconds{20};

// Decides when unit A sends its heartbeat: at the first poll, then every interval.
class HeartbeatSender {
public:
    explicit HeartbeatSender(Micros interval = kHeartbeatInterval) : interval_(interval) {}

    // The complete HEARTBEAT frame to write to the UART now, or nothing. The bytes stay valid until
    // the next poll().
    std::optional<std::span<const uint8_t>> poll(const Heartbeat& heartbeat, Micros now);

private:
    Micros interval_;
    std::optional<Micros> lastSentAt_;
    uint8_t nextSeq_ = 0;
    FrameBuffer frame_{};
};
