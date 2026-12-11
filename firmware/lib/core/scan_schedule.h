#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "scan_time.h"

// FIRMWARE_PLAN.md §4.2, docs/scanner.md.
// 5 kHz: one chain read plus one ADC conversion (about 46 µs, docs/analog.md) per tick.
struct ScanTiming {
    Micros tick = std::chrono::microseconds{200};  // one chain read and one ADC conversion
    uint8_t ticksPerSlot = 4;                      // ticks per 4051 address: 4 conversions averaged
};

// A 74HC4051 channel (= its address on ADDR0..2), 0..7.
struct MuxChannel {
    uint8_t value = 0;

    bool operator==(const MuxChannel&) const = default;
};

// ADDR2 is also the rotary phase line (FIRMWARE_PLAN.md §1.5): phase 1 = ADDR2 low = rotary
// pin 1 pulled up (channels 0..3), phase 2 = ADDR2 high = pin 1 sunk (channels 4..7).
enum class RotaryPhase : uint8_t { One, Two };

constexpr RotaryPhase phaseOf(MuxChannel channel) {
    return (channel.value & 0b100) == 0 ? RotaryPhase::One : RotaryPhase::Two;
}

// What to do in one tick: read the chain and run one ADC conversion, both under `channel`, which
// has settled. On the last tick of a slot, then switch the mux to `next`. Address and phase change
// only there, so the next read and conversion are a whole tick later.
struct ScanTick {
    MuxChannel channel;
    bool lastInSlot = false;
    MuxChannel next;

    RotaryPhase phase() const { return phaseOf(channel); }

    bool operator==(const ScanTick&) const = default;
};

// When the scanner runs and under which mux channel. Channels go in Gray order, so one address
// line changes per step.
class ScanSchedule {
public:
    static constexpr std::array<MuxChannel, 8> kChannelOrder = {
        {{0}, {1}, {3}, {2}, {6}, {7}, {5}, {4}}};

    explicit ScanSchedule(ScanTiming timing = {});

    // Set the mux to this channel before the first poll().
    static constexpr MuxChannel firstChannel() { return kChannelOrder[0]; }

    // The tick to run now, or nothing. The first poll only starts the clock, so the first read
    // comes a whole tick after the mux was set. A tick a whole period late or more is an overrun:
    // it runs once and the clock restarts from now, without catching up (FIRMWARE_PLAN.md §4.2).
    std::optional<ScanTick> poll(Micros now);

    uint32_t overruns() const { return overruns_; }

private:
    ScanTiming timing_;
    std::optional<Micros> due_;
    uint8_t slot_ = 0;
    uint8_t tickInSlot_ = 0;
    uint32_t overruns_ = 0;
};
