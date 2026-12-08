#pragma once

#include <cstdint>
#include <optional>

#include "input_state.h"
#include "scan_time.h"

// Defaults from FIRMWARE_PLAN.md §5.3; docs/rotary12.md.
struct Rotary12Timing {
    // Code must be identical this long to move to an adjacent position, or for the first
    // reading after boot (kRotaryStableTime). The bench needed 10 ms.
    Micros stable = std::chrono::milliseconds{20};
    // Same for any other jump (kRotaryJumpStableTime). Must be longer than the slowest turn
    // through the 12 <-> 1 boundary, whose contact state is the code of position 6.
    Micros jumpStable = std::chrono::milliseconds{1000};
};

// One phase-1 + phase-2 pair: switch pins 1..6 in bits 0..5, raw levels (1 = high).
struct Rotary12Sample {
    uint8_t phase1 = 0;
    uint8_t phase2 = 0;

    bool operator==(const Rotary12Sample&) const = default;
};

// Decoder and debouncer for the 7-contact, 12-position rotary switch (FIRMWARE_PLAN.md §5.3).
// Positions are 0..11 for positions 1..12.
class Rotary12 {
public:
    static constexpr uint8_t kPositions = kRotaryPositions;

    explicit Rotary12(Rotary12Timing timing = {});

    // Table lookup only: the position whose code this is, or nothing for an invalid code.
    static std::optional<uint8_t> decode(Rotary12Sample sample);

    // Call with each complete pair.
    void update(Rotary12Sample sample, Micros now);

    // The accepted position; nothing until the first one has been stable.
    std::optional<uint8_t> position() const { return position_; }

    // The last sample, for diagnostics; nothing before the first update.
    std::optional<Rotary12Sample> sample() const { return sample_; }

    // How many times an invalid code appeared (each run of the same invalid code counts once).
    uint32_t invalidCodes() const { return invalidCodes_; }

private:
    Rotary12Timing timing_;
    std::optional<Rotary12Sample> sample_;
    Micros sampleSince_{};
    std::optional<uint8_t> position_;
    uint32_t invalidCodes_ = 0;
};
