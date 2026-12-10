#pragma once

#include <cstdint>

// Noise statistics of one analog channel over a window of readings, in millivolts
// (docs/analog.md). Start a new window by assigning AnalogStats{}.
class AnalogStats {
public:
    void add(uint16_t millivolts);

    uint32_t count() const { return count_; }

    // All 0 while the window is empty.
    uint16_t min() const { return count_ == 0 ? 0 : min_; }
    uint16_t max() const { return max_; }
    uint16_t peakToPeak() const { return static_cast<uint16_t>(max() - min()); }
    float mean() const { return mean_; }
    float stddev() const;  // population standard deviation

private:
    uint32_t count_ = 0;
    uint16_t min_ = UINT16_MAX;
    uint16_t max_ = 0;
    // Welford's running mean and sum of squared differences: stable in single precision, where
    // "mean of squares minus square of mean" would lose all digits at ~3000 mV with ~1 mV noise.
    float mean_ = 0.0f;
    float sumSquaredDiffs_ = 0.0f;
};
