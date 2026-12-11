#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "hid_outputs.h"
#include "input_state.h"
#include "wiring_types.h"

// Unit A's bench test mapping: each local input goes straight to a fixed joystick output, so every
// input can be checked in a joystick tester. Not a master mode; mode 0 replaces it in M6.
// Layout: docs/one_to_one.md.
//   JA buttons 1-96: module m, J1 pin p -> (m - 1) * 8 + p; encoder and rotary pins stay off
//   JA axes:         analog channels 0-7, 0-3100 mV -> 0-32767
//   JB buttons 1-48: rotary r (0-3), position p (0-11) -> r * 12 + p + 1
//   JB axes:         encoders 0-7, centre + 1024 per click, wrapping
class OneToOneMap {
public:
    static constexpr std::size_t kMaxEncoders = kNumJoyAxes;  // one JB axis each
    static constexpr uint16_t kFullScaleMv = 3100;            // top of the usable ADC range (docs/analog.md)
    static constexpr uint16_t kAxisPerClick = 1024;           // 32 clicks per full range

    explicit constexpr OneToOneMap(const ScannerWiring& wiring) : claimed_(claimedChainBits(wiring)) {}

    // Everything neutral until the state is ready.
    Outputs map(const InputState& state) const;

private:
    std::array<uint8_t, kMaxModules> claimed_;
};

constexpr bool fitsOneToOne(const ScannerWiring& wiring) {
    return wiring.encoders.size() <= OneToOneMap::kMaxEncoders;
}
