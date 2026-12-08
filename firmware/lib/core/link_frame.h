#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cobs.h"

// Link framing (FIRMWARE_PLAN.md §6, docs/link.md):
//   COBS( type | seq | payload | CRC-16 little-endian ) + 0x00

enum class FrameType : uint8_t {
    State = 1,      // unit B -> unit A: full InputState
    Heartbeat = 2,  // unit A -> unit B
};

constexpr std::size_t kMaxFramePayload = 128;
constexpr std::size_t kFrameOverhead = 4;  // type, seq, CRC
constexpr std::size_t kMaxRawFrame = kMaxFramePayload + kFrameOverhead;
constexpr std::size_t kMaxEncodedFrame = cobsMaxEncodedSize(kMaxRawFrame) + 1;  // + delimiter

using FrameBuffer = std::array<uint8_t, kMaxEncodedFrame>;

struct Frame {
    FrameType type;
    uint8_t seq;
    std::span<const uint8_t> payload;
};

// Writes one complete frame, delimiter included, into `out`. Returns its length, or 0 if the
// payload is longer than kMaxFramePayload.
[[nodiscard]] std::size_t encodeFrame(FrameType type, uint8_t seq, std::span<const uint8_t> payload,
                                      FrameBuffer& out);

struct FrameReceiverStats {
    uint32_t frames = 0;       // valid frames
    uint32_t cobsErrors = 0;
    uint32_t crcErrors = 0;
    uint32_t tooShort = 0;     // fewer bytes than type + seq + CRC
    uint32_t tooLong = 0;      // more bytes than the largest frame before a delimiter
    uint32_t unknownType = 0;

    uint32_t errors() const { return cobsErrors + crcErrors + tooShort + tooLong + unknownType; }
};

// Assembles frames from received bytes. Anything that isn't a valid frame is counted and dropped;
// the receiver starts over at the next 0x00.
class FrameReceiver {
public:
    // Returns a frame when `byte` completed a valid one. Its payload points into the receiver
    // and is valid until the next feed().
    std::optional<Frame> feed(uint8_t byte);

    const FrameReceiverStats& stats() const { return stats_; }

private:
    std::optional<Frame> finishFrame();

    std::array<uint8_t, cobsMaxEncodedSize(kMaxRawFrame)> encoded_{};
    std::size_t length_ = 0;
    bool overflowed_ = false;
    std::array<uint8_t, kMaxRawFrame> decoded_{};
    FrameReceiverStats stats_;
};
