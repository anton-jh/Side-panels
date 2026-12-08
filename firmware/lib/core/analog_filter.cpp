#include "analog_filter.h"

#include <algorithm>
#include <cmath>

namespace {

uint16_t medianOf(const std::array<uint16_t, 3>& w) {
    return std::max(std::min(w[0], w[1]), std::min(std::max(w[0], w[1]), w[2]));
}

uint16_t toMillivolts(float value) {
    return static_cast<uint16_t>(std::lround(std::clamp(value, 0.0f, 65535.0f)));
}

}  // namespace

AnalogFilter::AnalogFilter(AnalogFilterConfig config)
    : oneEuro_(config.oneEuro), hysteresisMv_(config.hysteresisMv) {}

void AnalogFilter::update(uint16_t millivolts, Micros now) {
    // Before the first sample the window holds nothing, so the first sample fills all of it.
    std::array<uint16_t, 3> window = window_;
    if (!published_) {
        window.fill(millivolts);
    }
    window[oldest_] = millivolts;

    if (!oneEuro_.update(static_cast<float>(medianOf(window)), now)) {
        ++outOfOrderSamples_;
        return;
    }
    window_ = window;
    oldest_ = (oldest_ + 1) % window_.size();

    const float filtered = *oneEuro_.value();
    if (!published_ || std::abs(filtered - static_cast<float>(*published_)) > hysteresisMv_) {
        published_ = toMillivolts(filtered);
    }
}
