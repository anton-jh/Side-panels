#include "one_euro_filter.h"

#include <cmath>
#include <numbers>

namespace {

// Smoothing factor of a first-order low-pass with cutoff `cutoffHz`, for a sample `dtSeconds`
// after the previous one.
float smoothingFactor(float cutoffHz, float dtSeconds) {
    const float timeConstant = 1.0f / (2.0f * std::numbers::pi_v<float> * cutoffHz);
    return 1.0f / (1.0f + timeConstant / dtSeconds);
}

float lowPass(float previous, float sample, float factor) {
    return previous + factor * (sample - previous);
}

}  // namespace

OneEuroFilter::OneEuroFilter(OneEuroConfig config) : config_(config) {}

bool OneEuroFilter::update(float sample, Micros now) {
    if (!state_) {
        state_ = State{sample, 0.0f, now};
        return true;
    }
    if (now <= state_->time) {
        return false;
    }

    const float dt = std::chrono::duration<float>(now - state_->time).count();
    const float rawDerivative = (sample - state_->value) / dt;
    const float derivative =
        lowPass(state_->derivative, rawDerivative, smoothingFactor(config_.derivativeCutoffHz, dt));
    const float cutoff = config_.minCutoffHz + config_.beta * std::abs(derivative);

    state_ = State{lowPass(state_->value, sample, smoothingFactor(cutoff, dt)), derivative, now};
    return true;
}

std::optional<float> OneEuroFilter::value() const {
    if (!state_) {
        return std::nullopt;
    }
    return state_->value;
}
