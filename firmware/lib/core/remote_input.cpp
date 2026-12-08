#include "remote_input.h"

#include "link_messages.h"

RemoteInput::RemoteInput(RemoteExpectations expected) : expected_(expected) {}

void RemoteInput::onStateFrame(const Frame& frame, Micros now) {
    const std::optional<InputState> state =
        frame.type == FrameType::State ? parseState(frame.payload) : std::nullopt;
    if (!state) {
        ++stats_.invalidStates;
        return;
    }

    const bool sameBoot = presence_.present(now) && last_ && last_->bootId == state->bootId;
    if (sameBoot && frame.seq != lastSeq_) {
        stats_.lostFrames += static_cast<uint8_t>(frame.seq - lastSeq_ - 1);
    }
    const bool wasUsable = sameBoot && last_->ready;
    if (state->ready && !wasUsable) {
        ++session_;
    }

    last_ = state;
    lastSeq_ = frame.seq;
    presence_.frameReceived(now);
}

std::optional<InputState> RemoteInput::current(Micros now) const {
    if (!present(now) || !last_->ready) {
        return std::nullopt;
    }
    return last_;
}
