#include "state_sender.h"

#include <algorithm>

StateSender::StateSender(StateSendTiming timing) : timing_(timing) {}

std::optional<std::span<const uint8_t>> StateSender::poll(const InputState& state, Micros now) {
    StatePayload payload{};
    const std::size_t length = encodeState(state, payload);
    if (length == 0) {
        ++unencodableStates_;
        return std::nullopt;
    }
    const bool changed = length != lastLength_ ||
                         !std::equal(payload.begin(), payload.begin() + static_cast<std::ptrdiff_t>(length),
                                     lastPayload_.begin());

    if (lastSentAt_) {
        const Micros elapsed = now - *lastSentAt_;
        const bool due = elapsed >= timing_.maxInterval || (changed && elapsed >= timing_.minInterval);
        if (!due) {
            return std::nullopt;
        }
    }

    lastPayload_ = payload;
    lastLength_ = length;
    lastSentAt_ = now;
    const std::size_t frameLength =
        encodeFrame(FrameType::State, nextSeq_++, std::span<const uint8_t>(payload.data(), length), frame_);
    return std::span<const uint8_t>(frame_.data(), frameLength);
}
