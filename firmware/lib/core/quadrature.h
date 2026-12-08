#pragma once

#include <cstdint>
#include <optional>

// Not constexpr: reaching it while evaluating a consteval constructor is a compile error.
void stepsPerDetentMustBe1Or2Or4();

// Quadrature state changes between two detent clicks: 4 (one full A/B cycle, e.g. EC11), 2 or 1.
// Checked at compile time.
class StepsPerDetent {
public:
    consteval explicit StepsPerDetent(int steps) : value_(static_cast<uint8_t>(steps)) {
        if (steps != 1 && steps != 2 && steps != 4) {
            stepsPerDetentMustBe1Or2Or4();
        }
    }

    constexpr uint8_t value() const { return value_; }

private:
    uint8_t value_;
};

struct QuadratureConfig {
    StepsPerDetent stepsPerDetent{4};
    bool invert = false;
};

// Polled quadrature encoder decoder (FIRMWARE_PLAN.md §5.2, docs/encoders.md). Counts only when
// the encoder arrives at a detent state, so contact bounce never produces a count.
class QuadratureDecoder {
public:
    explicit QuadratureDecoder(QuadratureConfig config = {});

    // Logical contact levels: true = closed (active).
    void update(bool a, bool b);

    // Cumulative clicks; wraps. Consumers take differences: int16_t(now - last).
    int16_t count() const { return count_; }

    // Samples where both contacts changed at once: a state was missed between two samples.
    uint32_t skippedStates() const { return skippedStates_; }

private:
    QuadratureConfig config_;
    std::optional<uint8_t> state_;  // 0..3 along the Gray sequence; unknown before the first sample
    int8_t stepsSinceDetent_ = 0;
    int16_t count_ = 0;
    uint32_t skippedStates_ = 0;
};
