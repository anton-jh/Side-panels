#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "analog_filter.h"
#include "debounce.h"
#include "input_state.h"
#include "quadrature.h"
#include "rotary12.h"
#include "scan_schedule.h"
#include "scan_time.h"
#include "wiring_types.h"

struct InputProcessorConfig {
    DebounceTiming debounce{};
    Rotary12Timing rotary{};
    AnalogFilterConfig analog{};
    Micros readyAfter = std::chrono::milliseconds{50};  // every debouncer and filter has filled
};

// Turns the scanner's raw reads into a unit's InputState, as described by its wiring table
// (FIRMWARE_PLAN.md §4.2, §5, docs/scanner.md).
class InputProcessor {
public:
    explicit InputProcessor(const ScannerWiring& wiring, InputProcessorConfig config = {});

    // One chain read: one byte per module in chain order, raw levels (0 = active). Modules
    // missing from `raw` read as inactive; bytes past the wiring's module count are ignored.
    void onChainRead(std::span<const uint8_t> raw, const ScanTick& tick, Micros now);

    // The averaged, calibrated ADC reading of one mux visit.
    void onAnalog(MuxChannel channel, uint16_t millivolts, Micros now);

    // Writes the scanned fields and leaves the rest as they are: the scan loop sets scanOverruns;
    // unit B sets bootId, buildId and linkRxErrors on core 0 before sending (docs/link.md).
    void fill(InputState& state, Micros now) const;

private:
    // Switch pins 1..6 of each rotary in bits 0..5, raw levels.
    std::array<uint8_t, kNumRotaries> rotaryPins(const std::array<uint8_t, kMaxModules>& levels) const;

    ScannerWiring wiring_;
    Micros readyAfter_;
    uint32_t wiringHash_;
    DebounceBank<kMaxModules> debounce_;
    std::array<QuadratureDecoder, kMaxEncoders> encoders_;
    std::array<Rotary12, kNumRotaries> rotaries_;
    std::array<AnalogFilter, kNumAnalog> analog_;

    // The previous read's rotary pins, paired with the first read after each phase change.
    std::optional<RotaryPhase> lastPhase_;
    std::array<uint8_t, kNumRotaries> lastRotaryPins_{};

    std::optional<Micros> firstRead_;
};
