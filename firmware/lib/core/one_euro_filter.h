#pragma once

#include <optional>

#include "scan_time.h"

// Starting values; tune on the bench (FIRMWARE_PLAN.md §5.5, docs/analog_filter.md).
// The units follow the input: for millivolts, beta is in Hz per (mV/s).
struct OneEuroConfig {
    float minCutoffHz = 1.0f;         // smoothing at rest: lower = less jitter, more lag
    float beta = 0.05f;               // how fast the cutoff rises with speed: higher = less lag (tuned M3)
    float derivativeCutoffHz = 1.0f;  // smoothing of the speed estimate
};

// One Euro filter (Casiez et al., 2012): a low-pass filter whose cutoff rises with the speed
// of the input, so it smooths heavily while the input is still and lightly while it moves.
class OneEuroFilter {
public:
    explicit OneEuroFilter(OneEuroConfig config = {});

    // Returns false, and changes nothing, if `now` is not later than the previous sample.
    // The first sample is taken as the value as it is.
    [[nodiscard]] bool update(float sample, Micros now);

    // The filtered value; nothing before the first sample.
    std::optional<float> value() const;

private:
    struct State {
        float value;
        float derivative;  // input units per second
        Micros time;
    };

    OneEuroConfig config_;
    std::optional<State> state_;
};
