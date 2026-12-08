#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "input_state.h"
#include "link_frame.h"
#include "link_messages.h"
#include "scan_time.h"

// FIRMWARE_PLAN.md §6, docs/link.md.
struct StateSendTiming {
    Micros minInterval = std::chrono::milliseconds{2};   // at most 500 frames/s
    Micros maxInterval = std::chrono::milliseconds{10};  // at least 100 frames/s, even unchanged
};

// Decides when unit B sends its state: as soon as anything changed, but at most every
// minInterval, and at least every maxInterval.
class StateSender {
public:
    explicit StateSender(StateSendTiming timing = {});

    // The complete STATE frame to write to the UART now, or nothing. The bytes stay valid until
    // the next poll(). A state that can't be encoded is never sent (unit A then sees unit B as
    // absent) and is counted.
    std::optional<std::span<const uint8_t>> poll(const InputState& state, Micros now);

    uint32_t unencodableStates() const { return unencodableStates_; }

private:
    StateSendTiming timing_;
    StatePayload lastPayload_{};
    std::size_t lastLength_ = 0;
    std::optional<Micros> lastSentAt_;
    uint8_t nextSeq_ = 0;
    FrameBuffer frame_{};
    uint32_t unencodableStates_ = 0;
};
