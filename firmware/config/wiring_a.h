#pragma once

#include "wiring_types.h"

// Unit A: what is connected to which terminal. Scanner part (docs/wiring.md, FIRMWARE_PLAN.md §5.7).
namespace wiring_a {

using namespace terminals;

constexpr ScannerWiring kScanner{.numModules = 10};
static_assert(wiringIsValid(kScanner));

}  // namespace wiring_a
