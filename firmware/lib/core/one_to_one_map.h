#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "hid_outputs.h"
#include "input_state.h"
#include "wiring_types.h"

// Buttons one unit needs on its joystick in the 1:1 test mapping: 8 per module, 12 per rotary,
// 4 per encoder (docs/one_to_one.md).
constexpr std::size_t oneToOneButtons(const ScannerWiring& wiring) {
    return 8 * std::size_t{wiring.numModules} + 12 * wiring.rotaries.size() + 4 * wiring.encoders.size();
}

constexpr bool fitsOneToOne(const ScannerWiring& wiring) {
    return oneToOneButtons(wiring) <= JoyButton::kCount;
}

// One unit's inputs on one joystick, laid out by the unit's wiring table:
//   buttons 1 .. 8N:   module m, J1 pin p -> (m - 1) * 8 + p; encoder and rotary pins stay off
//   next 12 per rotary: rotary r, position p (0-11) -> 8N + 12r + p + 1
//   next 4 per encoder: encoder e -> one of its 4 buttons, by count & 3 (steps once per click)
//   axes:               analog channels 0-7, 0-3100 mV -> 0-32767
class OneToOneJoystick {
public:
    static constexpr uint16_t kFullScaleMv = 3100;  // top of the usable ADC range (docs/analog.md)
    static constexpr std::size_t kButtonsPerRotary = 12;
    static constexpr std::size_t kButtonsPerEncoder = 4;

    explicit constexpr OneToOneJoystick(const ScannerWiring& wiring)
        : claimed_(claimedChainBits(wiring)),
          numModules_(wiring.numModules),
          numRotaries_(wiring.rotaries.size()),
          numEncoders_(wiring.encoders.size()) {}

    // Everything neutral until the state is ready.
    JoystickOutputs map(const InputState& state) const;

private:
    std::array<uint8_t, kMaxModules> claimed_;
    std::size_t numModules_;
    std::size_t numRotaries_;
    std::size_t numEncoders_;
};

// Unit A's bench test mapping: unit A's inputs on JA, unit B's on JB, each input straight to a fixed
// output, so every input can be checked in a joystick tester. Not a master mode; mode 0 replaces it
// in M6. Layout: docs/one_to_one.md.
class OneToOneMap {
public:
    constexpr OneToOneMap(const ScannerWiring& unitA, const ScannerWiring& unitB) : unitA_(unitA), unitB_(unitB) {}

    // A unit whose state isn't ready (unit B absent: a default InputState) gives a neutral joystick.
    Outputs map(const InputState& unitA, const InputState& unitB) const;

private:
    OneToOneJoystick unitA_;
    OneToOneJoystick unitB_;
};
