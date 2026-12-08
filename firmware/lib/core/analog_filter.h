#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "one_euro_filter.h"
#include "scan_time.h"

// FIRMWARE_PLAN.md §5.5, docs/analog_filter.md.
struct AnalogFilterConfig {
    OneEuroConfig oneEuro{};
    float hysteresisMv = 3.0f;  // about 4 ADC counts: hides last-bit flicker
};

// Value filter for one analog channel, fed once per mux visit with the averaged, calibrated
// reading: median of 3 visits (removes single spikes), then a One Euro filter, then hysteresis
// on the published value.
class AnalogFilter {
public:
    explicit AnalogFilter(AnalogFilterConfig config = {});

    void update(uint16_t millivolts, Micros now);

    // The published value; nothing before the first sample. The first sample is published as it is.
    std::optional<uint16_t> value() const { return published_; }

    // Samples refused because their time was not later than the previous one.
    uint32_t outOfOrderSamples() const { return outOfOrderSamples_; }

private:
    std::array<uint16_t, 3> window_{};
    std::size_t oldest_ = 0;
    OneEuroFilter oneEuro_;
    float hysteresisMv_;
    std::optional<uint16_t> published_;
    uint32_t outOfOrderSamples_ = 0;
};
