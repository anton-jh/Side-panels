#pragma once

#include <cstdint>
#include <optional>

#include "input_state.h"
#include "link_frame.h"
#include "link_presence.h"
#include "scan_time.h"

// What unit A expects unit B to report: its own build, and unit B's wiring as compiled into unit A.
struct RemoteExpectations {
    uint32_t wiringHash = 0;
    uint32_t buildId = 0;
};

struct RemoteInputStats {
    uint32_t invalidStates = 0;  // valid frames that weren't a parseable STATE
    uint32_t lostFrames = 0;     // gaps in seq while unit B stayed present
};

// Unit A's view of unit B (FIRMWARE_PLAN.md §6, docs/link.md).
class RemoteInput {
public:
    explicit RemoteInput(RemoteExpectations expected);

    // Pass every valid STATE frame from the FrameReceiver.
    void onStateFrame(const Frame& frame, Micros now);

    // A valid STATE frame arrived within the last kStateTimeout.
    bool present(Micros now) const { return presence_.present(now); }

    // Unit B's state; nothing while unit B is absent or not ready yet. Remote inputs are then neutral.
    std::optional<InputState> current(Micros now) const;

    // Counts up each time unit B's state becomes usable: first appearance, return after an
    // absence, or a reboot. The mapping re-baselines when it changes, so nothing fires.
    uint32_t session() const { return session_; }

    // Unit B, while present, was flashed with other wiring or another build. Warn, keep going.
    bool wiringMismatch(Micros now) const { return present(now) && last_->wiringHash != expected_.wiringHash; }
    bool buildMismatch(Micros now) const { return present(now) && last_->buildId != expected_.buildId; }

    // The last valid STATE and when it arrived, even while unit B is absent: for the console only.
    const std::optional<InputState>& last() const { return last_; }
    std::optional<Micros> lastFrameAt() const { return presence_.lastFrameAt(); }

    const RemoteInputStats& stats() const { return stats_; }

private:
    RemoteExpectations expected_;
    LinkPresence presence_{kStateTimeout};
    std::optional<InputState> last_;
    uint8_t lastSeq_ = 0;
    uint32_t session_ = 0;
    RemoteInputStats stats_;
};
