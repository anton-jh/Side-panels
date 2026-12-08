#include "link_frame.h"

#include "crc16.h"

namespace {

bool isKnownType(uint8_t type) {
    return type == static_cast<uint8_t>(FrameType::State) ||
           type == static_cast<uint8_t>(FrameType::Heartbeat);
}

}  // namespace

std::size_t encodeFrame(FrameType type, uint8_t seq, std::span<const uint8_t> payload, FrameBuffer& out) {
    if (payload.size() > kMaxFramePayload) {
        return 0;
    }
    std::array<uint8_t, kMaxRawFrame> raw{};
    std::size_t length = 0;
    raw[length++] = static_cast<uint8_t>(type);
    raw[length++] = seq;
    for (const uint8_t byte : payload) {
        raw[length++] = byte;
    }
    const uint16_t crc = crc16(std::span<const uint8_t>(raw.data(), length));
    raw[length++] = static_cast<uint8_t>(crc & 0xFFu);
    raw[length++] = static_cast<uint8_t>(crc >> 8);

    // Always fits: out is sized for the largest raw frame.
    const std::size_t encoded = *cobsEncode(std::span<const uint8_t>(raw.data(), length), out);
    out[encoded] = 0x00;
    return encoded + 1;
}

std::optional<Frame> FrameReceiver::feed(uint8_t byte) {
    if (byte == 0x00) {
        return finishFrame();
    }
    if (length_ == encoded_.size()) {
        overflowed_ = true;
    } else {
        encoded_[length_++] = byte;
    }
    return std::nullopt;
}

std::optional<Frame> FrameReceiver::finishFrame() {
    const std::size_t encodedLength = length_;
    const bool overflowed = overflowed_;
    length_ = 0;
    overflowed_ = false;

    if (overflowed) {
        ++stats_.tooLong;
        return std::nullopt;
    }
    if (encodedLength == 0) {
        return std::nullopt;  // two delimiters in a row: nothing to decode
    }
    const auto decoded = cobsDecode(std::span<const uint8_t>(encoded_.data(), encodedLength), decoded_);
    if (!decoded) {
        ++stats_.cobsErrors;
        return std::nullopt;
    }
    const std::size_t length = *decoded;
    if (length < kFrameOverhead) {
        ++stats_.tooShort;
        return std::nullopt;
    }
    const std::size_t crcAt = length - 2;
    const auto received = static_cast<uint16_t>(decoded_[crcAt] | (decoded_[crcAt + 1] << 8));
    if (crc16(std::span<const uint8_t>(decoded_.data(), crcAt)) != received) {
        ++stats_.crcErrors;
        return std::nullopt;
    }
    if (!isKnownType(decoded_[0])) {
        ++stats_.unknownType;
        return std::nullopt;
    }
    ++stats_.frames;
    return Frame{static_cast<FrameType>(decoded_[0]), decoded_[1],
                 std::span<const uint8_t>(decoded_.data() + 2, crcAt - 2)};
}
