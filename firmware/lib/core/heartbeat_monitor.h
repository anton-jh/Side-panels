#pragma once

#include <cstdint>
#include <optional>

#include "link_frame.h"
#include "link_messages.h"
#include "link_presence.h"
#include "scan_time.h"

// Unit A as seen by unit B (FIRMWARE_PLAN.md §6, docs/link.md).
class HeartbeatMonitor {
public:
    explicit HeartbeatMonitor(uint32_t ownBuildId) : ownBuildId_(ownBuildId) {}

    // Pass every valid frame from the FrameReceiver. Anything but a valid HEARTBEAT is counted.
    void onFrame(const Frame& frame, Micros now);

    // A valid heartbeat arrived within the last kHeartbeatTimeout.
    bool present(Micros now) const { return presence_.present(now); }

    // Unit A, while present, runs another build than this unit. Warn, keep going.
    bool buildMismatch(Micros now) const { return present(now) && last_->buildId != ownBuildId_; }

    // The last valid heartbeat and when it arrived, even while unit A is absent: for the console.
    const std::optional<Heartbeat>& last() const { return last_; }
    std::optional<Micros> lastFrameAt() const { return presence_.lastFrameAt(); }

    uint32_t invalidHeartbeats() const { return invalidHeartbeats_; }

private:
    uint32_t ownBuildId_;
    LinkPresence presence_{kHeartbeatTimeout};
    std::optional<Heartbeat> last_;
    uint32_t invalidHeartbeats_ = 0;
};
