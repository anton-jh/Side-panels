#include "link_messages.h"

namespace {

constexpr uint8_t kFlagReady = 0x01;
constexpr uint8_t kKnownFlags = kFlagReady;

bool countsWithinLimits(std::size_t numModules, std::size_t numEncoders) {
    return numModules >= 1 && numModules <= kMaxModules && numEncoders <= kMaxEncoders;
}

class ByteWriter {
public:
    explicit ByteWriter(std::span<uint8_t> out) : out_(out) {}

    void u8(uint8_t value) { out_[length_++] = value; }
    void u16(uint16_t value) {
        u8(static_cast<uint8_t>(value & 0xFFu));
        u8(static_cast<uint8_t>(value >> 8));
    }
    void u32(uint32_t value) {
        u16(static_cast<uint16_t>(value & 0xFFFFu));
        u16(static_cast<uint16_t>(value >> 16));
    }

    std::size_t length() const { return length_; }

private:
    std::span<uint8_t> out_;
    std::size_t length_ = 0;
};

// Callers check the total length first, so reads never run past the end.
class ByteReader {
public:
    explicit ByteReader(std::span<const uint8_t> in) : in_(in) {}

    uint8_t u8() { return in_[position_++]; }
    uint16_t u16() {
        const uint8_t low = u8();
        return static_cast<uint16_t>(low | (u8() << 8));
    }
    uint32_t u32() {
        const uint16_t low = u16();
        return low | (static_cast<uint32_t>(u16()) << 16);
    }

private:
    std::span<const uint8_t> in_;
    std::size_t position_ = 0;
};

void writeDiagnostics(ByteWriter& w, const InputDiagnostics& d) {
    w.u16(d.invalidRotaryCodes);
    w.u16(d.encoderSkippedStates);
    w.u16(d.analogOutOfOrder);
    w.u16(d.scanOverruns);
    w.u16(d.linkRxErrors);
}

InputDiagnostics readDiagnostics(ByteReader& r) {
    InputDiagnostics d;
    d.invalidRotaryCodes = r.u16();
    d.encoderSkippedStates = r.u16();
    d.analogOutOfOrder = r.u16();
    d.scanOverruns = r.u16();
    d.linkRxErrors = r.u16();
    return d;
}

}  // namespace

std::size_t encodeState(const InputState& state, StatePayload& out) {
    if (!countsWithinLimits(state.numModules, state.numEncoders)) {
        return 0;
    }
    ByteWriter w(out);
    w.u32(state.bootId);
    w.u32(state.wiringHash);
    w.u32(state.buildId);
    w.u8(state.ready ? kFlagReady : 0);
    w.u8(state.numModules);
    w.u8(state.numEncoders);
    for (std::size_t i = 0; i < state.numModules; ++i) {
        w.u8(state.board[i]);
    }
    for (std::size_t i = 0; i < state.numEncoders; ++i) {
        w.u16(static_cast<uint16_t>(state.encoderCount[i]));
    }
    for (const int8_t position : state.rotaryPos) {
        w.u8(static_cast<uint8_t>(position));
    }
    for (const uint16_t millivolts : state.analogMv) {
        w.u16(millivolts);
    }
    writeDiagnostics(w, state.diagnostics);
    return w.length();
}

std::optional<InputState> parseState(std::span<const uint8_t> payload) {
    if (payload.size() < kStateFixedSize) {
        return std::nullopt;
    }
    ByteReader r(payload);
    InputState state;
    state.bootId = r.u32();
    state.wiringHash = r.u32();
    state.buildId = r.u32();
    const uint8_t flags = r.u8();
    state.numModules = r.u8();
    state.numEncoders = r.u8();
    if ((flags & ~kKnownFlags) != 0 || !countsWithinLimits(state.numModules, state.numEncoders) ||
        payload.size() != stateSize(state.numModules, state.numEncoders)) {
        return std::nullopt;
    }
    state.ready = (flags & kFlagReady) != 0;
    for (std::size_t i = 0; i < state.numModules; ++i) {
        state.board[i] = r.u8();
    }
    for (std::size_t i = 0; i < state.numEncoders; ++i) {
        state.encoderCount[i] = static_cast<int16_t>(r.u16());
    }
    for (int8_t& position : state.rotaryPos) {
        position = static_cast<int8_t>(r.u8());
        if (position < kRotaryUnknown || position >= kRotaryPositions) {
            return std::nullopt;
        }
    }
    for (uint16_t& millivolts : state.analogMv) {
        millivolts = r.u16();
    }
    state.diagnostics = readDiagnostics(r);
    return state;
}

void encodeHeartbeat(const Heartbeat& heartbeat, HeartbeatPayload& out) {
    ByteWriter w(out);
    w.u32(heartbeat.buildId);
}

std::optional<Heartbeat> parseHeartbeat(std::span<const uint8_t> payload) {
    if (payload.size() != kHeartbeatSize) {
        return std::nullopt;
    }
    ByteReader r(payload);
    return Heartbeat{r.u32()};
}
