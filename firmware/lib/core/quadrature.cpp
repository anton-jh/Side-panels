#include "quadrature.h"

namespace {

// Position along the Gray sequence (A, B): open-open, closed-open, closed-closed, open-closed.
// State 0, both contacts open, is the detent state (EC11-style encoders rest there).
uint8_t stateOf(bool a, bool b) {
    if (a) {
        return b ? 2 : 1;
    }
    return b ? 3 : 0;
}

}  // namespace

QuadratureDecoder::QuadratureDecoder(QuadratureConfig config) : config_(config) {}

void QuadratureDecoder::update(bool a, bool b) {
    const uint8_t state = stateOf(a, b);
    if (!state_) {
        state_ = state;
        return;
    }

    switch ((state - *state_) & 3) {
        case 0:
            return;
        case 1:
            ++stepsSinceDetent_;
            break;
        case 3:
            --stepsSinceDetent_;
            break;
        default:  // 2: the direction is unknown, so the steps so far can't be trusted either
            ++skippedStates_;
            stepsSinceDetent_ = 0;
            break;
    }
    state_ = state;

    const uint8_t stepsPerDetent = config_.stepsPerDetent.value();
    if (state % stepsPerDetent != 0) {
        return;
    }
    const int clicks = stepsSinceDetent_ / stepsPerDetent;
    stepsSinceDetent_ = 0;
    count_ = static_cast<int16_t>(count_ + (config_.invert ? -clicks : clicks));  // wraps (C++20)
}
