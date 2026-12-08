#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "input_state.h"
#include "link_frame.h"

// Payloads of the link frames, as explicit little-endian bytes (docs/link.md). Both units are
// always built from the same commit, so there is no versioning: anything that doesn't match
// exactly is rejected.

// STATE payload: fixed part, then numModules board bytes and numEncoders counters.
constexpr std::size_t kDiagnosticsSize = 2 * 5;
static_assert(sizeof(InputDiagnostics) == kDiagnosticsSize, "update the STATE layout");
constexpr std::size_t kStateFixedSize = 4 + 4 + 4 + 1 + 1 + 1  // ids, flags, counts
                                        + kNumRotaries + 2 * kNumAnalog + kDiagnosticsSize;
constexpr std::size_t stateSize(std::size_t numModules, std::size_t numEncoders) {
    return kStateFixedSize + numModules + 2 * numEncoders;
}
constexpr std::size_t kMaxStateSize = stateSize(kMaxModules, kMaxEncoders);
static_assert(kMaxStateSize <= kMaxFramePayload);

using StatePayload = std::array<uint8_t, kMaxStateSize>;

// Writes the STATE payload; returns its length, or 0 if numModules or numEncoders is outside the
// board limits (numModules 0 = the scanner hasn't published yet). parseState checks the same.
[[nodiscard]] std::size_t encodeState(const InputState& state, StatePayload& out);

// Parses a received STATE payload. Nothing if the length, a count, a position or a flag is invalid.
std::optional<InputState> parseState(std::span<const uint8_t> payload);

// Unit A -> unit B.
struct Heartbeat {
    uint32_t buildId = 0;

    bool operator==(const Heartbeat&) const = default;
};

constexpr std::size_t kHeartbeatSize = 4;
using HeartbeatPayload = std::array<uint8_t, kHeartbeatSize>;

void encodeHeartbeat(const Heartbeat& heartbeat, HeartbeatPayload& out);
std::optional<Heartbeat> parseHeartbeat(std::span<const uint8_t> payload);
