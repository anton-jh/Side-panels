#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Board limits shared by both units (FIRMWARE_PLAN.md §5.6).
constexpr std::size_t kMaxModules = 12;   // shift-register modules per chain
constexpr std::size_t kMaxEncoders = 32;  // 2 chain bits each
constexpr std::size_t kNumRotaries = 4;   // one phase transistor each (FIRMWARE_PLAN.md §1.5)
constexpr std::size_t kNumAnalog = 8;     // 74HC4051 channels

constexpr int8_t kRotaryPositions = 12;
constexpr int8_t kRotaryUnknown = -1;

// Error totals since boot, so unit B's counters reach unit A's console. They wrap.
struct InputDiagnostics {
    uint16_t invalidRotaryCodes = 0;
    uint16_t encoderSkippedStates = 0;
    uint16_t analogOutOfOrder = 0;
    uint16_t scanOverruns = 0;
    uint16_t linkRxErrors = 0;

    bool operator==(const InputDiagnostics&) const = default;
};

// The one shared contract between the scanner, the link and the mapping: unit A's local inputs,
// unit A's view of unit B, and unit B all use this type. Full state, never deltas (docs/link.md).
struct InputState {
    uint32_t bootId = 0;      // random per boot: a change means the unit rebooted
    uint32_t wiringHash = 0;  // hash of the scanner part of the wiring table
    uint32_t buildId = 0;     // see docs/build.md
    bool ready = false;       // every debouncer and filter has had time to fill

    // Debounced chain bits, logical (1 = active): byte = module, bit 7 = J1 pin 1 (§1.2).
    uint8_t numModules = 0;
    std::array<uint8_t, kMaxModules> board{};

    uint8_t numEncoders = 0;
    std::array<int16_t, kMaxEncoders> encoderCount{};  // cumulative clicks, wrapping

    std::array<int8_t, kNumRotaries> rotaryPos{kRotaryUnknown, kRotaryUnknown, kRotaryUnknown,
                                               kRotaryUnknown};  // 0..11, or unknown / not fitted

    std::array<uint16_t, kNumAnalog> analogMv{};  // filtered, 4051 channel order

    InputDiagnostics diagnostics{};

    bool operator==(const InputState&) const = default;
};
