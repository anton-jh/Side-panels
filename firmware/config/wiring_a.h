#pragma once

#include "wiring_types.h"

// Unit A: what is connected to which terminal. Scanner part (docs/wiring.md, FIRMWARE_PLAN.md §5.7).
namespace wiring_a {

using namespace terminals;

// Bench test parts until the real wiring is decided.
constexpr EncoderDef kEncoders[] = {
    {T(M1, 1), T(M1, 2)},
};
constexpr RotaryDef kRotaries[] = {
    {{T(M2, 1), T(M2, 2), T(M2, 3), T(M2, 4), T(M2, 5), T(M2, 6)}},
};

constexpr ScannerWiring kScanner{
    .numModules = 11,
    .encoders = kEncoders,
    .rotaries = kRotaries,
    .analog = {AnalogUse::Used},  // channel 0
};
static_assert(wiringIsValid(kScanner));

}  // namespace wiring_a
