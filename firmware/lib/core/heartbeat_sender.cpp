#include "heartbeat_sender.h"

std::optional<std::span<const uint8_t>> HeartbeatSender::poll(const Heartbeat& heartbeat, Micros now) {
    if (lastSentAt_ && now - *lastSentAt_ < interval_) {
        return std::nullopt;
    }
    lastSentAt_ = now;
    HeartbeatPayload payload{};
    encodeHeartbeat(heartbeat, payload);
    const std::size_t length = encodeFrame(FrameType::Heartbeat, nextSeq_++, payload, frame_);
    return std::span<const uint8_t>(frame_.data(), length);
}
