#include "analog_stats.h"

#include <cmath>

void AnalogStats::add(uint16_t millivolts) {
    ++count_;
    if (millivolts < min_) {
        min_ = millivolts;
    }
    if (millivolts > max_) {
        max_ = millivolts;
    }
    const float value = static_cast<float>(millivolts);
    const float delta = value - mean_;
    mean_ += delta / static_cast<float>(count_);
    sumSquaredDiffs_ += delta * (value - mean_);
}

float AnalogStats::stddev() const {
    if (count_ == 0) {
        return 0.0f;
    }
    return std::sqrt(sumSquaredDiffs_ / static_cast<float>(count_));
}
