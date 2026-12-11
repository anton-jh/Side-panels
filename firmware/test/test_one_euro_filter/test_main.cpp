#include <unity.h>

#include <algorithm>
#include <cstdint>

#include "one_euro_filter.h"

using namespace std::chrono_literals;

namespace {

constexpr Micros kVisit = 6400us;  // one mux visit per channel (~156 Hz, docs/scanner.md)
constexpr int kVisitsPerSecond = 156;

// Deterministic noise in [-amplitude, +amplitude].
class Noise {
public:
    float next(float amplitude) {
        state_ = state_ * 1664525u + 1013904223u;
        const float unit = static_cast<float>(state_ >> 8) / static_cast<float>(1u << 24);  // [0, 1)
        return (unit * 2.0f - 1.0f) * amplitude;
    }

private:
    uint32_t state_ = 12345;
};

void feed(OneEuroFilter& filter, float sample, Micros now) {
    TEST_ASSERT_TRUE(filter.update(sample, now));
}

void test_nothing_before_first_sample() {
    OneEuroFilter filter;
    TEST_ASSERT_FALSE(filter.value().has_value());
}

void test_first_sample_is_taken_as_it_is() {
    OneEuroFilter filter;
    feed(filter, 1234.0f, 5ms);
    TEST_ASSERT_EQUAL_FLOAT(1234.0f, *filter.value());
}

void test_constant_input_stays_exactly_constant() {
    OneEuroFilter filter;
    Micros t = 0us;
    for (int i = 0; i < 2000; ++i, t += kVisit) {
        feed(filter, 1500.0f, t);
        TEST_ASSERT_EQUAL_FLOAT(1500.0f, *filter.value());
    }
}

// ±3 mV: the visit-to-visit noise of a pot at rest on unit A (3–7 mV peak to peak per second,
// docs/analog_filter.md).
void test_noise_at_rest_is_damped() {
    OneEuroFilter filter;
    Noise noise;
    Micros t = 0us;
    for (int i = 0; i < 3 * kVisitsPerSecond; ++i, t += kVisit) {  // settle for 3 s
        feed(filter, 1500.0f + noise.next(3.0f), t);
    }
    float low = 1e9f;
    float high = -1e9f;
    for (int i = 0; i < 10 * kVisitsPerSecond; ++i, t += kVisit) {
        feed(filter, 1500.0f + noise.next(3.0f), t);
        low = std::min(low, *filter.value());
        high = std::max(high, *filter.value());
    }
    TEST_ASSERT_LESS_THAN_FLOAT(3.6f, high - low);  // input spans 6 mV
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 1500.0f, (high + low) / 2.0f);
}

void test_fast_movement_follows_with_little_lag() {
    OneEuroFilter filter;
    Micros t = 0us;
    feed(filter, 0.0f, t);
    // 0 -> 3000 mV in 300 ms: a quick full sweep of a pot.
    float sample = 0.0f;
    for (int i = 1; i <= 47; ++i) {  // 47 visits of 6.4 ms
        t += kVisit;
        sample = static_cast<float>(i) * 3000.0f / 47.0f;
        feed(filter, sample, t);
    }
    TEST_ASSERT_LESS_THAN_FLOAT(60.0f, sample - *filter.value());
    for (int i = 0; i < kVisitsPerSecond; ++i) {  // then held for 1 s
        t += kVisit;
        feed(filter, 3000.0f, t);
    }
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 3000.0f, *filter.value());
}

void test_slow_movement_is_smoothed_more_than_fast() {
    OneEuroFilter slow;
    OneEuroFilter fast;
    Micros t = 0us;
    feed(slow, 0.0f, t);
    feed(fast, 0.0f, t);
    for (int i = 1; i <= 100; ++i) {
        t += kVisit;
        feed(slow, static_cast<float>(i) * 1.28f, t);   // 200 mV/s
        feed(fast, static_cast<float>(i) * 128.0f, t);  // 20000 mV/s
    }
    const float slowLagRatio = (128.0f - *slow.value()) / 128.0f;
    const float fastLagRatio = (12800.0f - *fast.value()) / 12800.0f;
    TEST_ASSERT_GREATER_THAN_FLOAT(fastLagRatio * 5.0f, slowLagRatio);
}

// Steps 1000 -> 2000 mV and returns the value `at` after the step, sampled every `period`.
float stepResponse(Micros period, Micros at) {
    OneEuroFilter filter;
    Micros t = 0us;
    feed(filter, 1000.0f, t);
    while (t < at) {
        t += period;
        feed(filter, 2000.0f, t);
    }
    return *filter.value();
}

void test_result_does_not_depend_on_the_sample_rate() {
    // 6.4 ms vs 12.8 ms between visits. The filter is a discrete approximation, so allow 3% of
    // the step.
    for (const Micros at : {Micros{64ms}, Micros{256ms}, Micros{1280ms}}) {
        TEST_ASSERT_FLOAT_WITHIN(30.0f, stepResponse(6400us, at), stepResponse(12800us, at));
    }
}

void test_out_of_order_sample_is_refused_and_changes_nothing() {
    OneEuroFilter filter;
    OneEuroFilter reference;  // gets only the accepted samples
    feed(filter, 1000.0f, 10ms);
    feed(reference, 1000.0f, 10ms);
    TEST_ASSERT_FALSE(filter.update(3000.0f, 10ms));
    TEST_ASSERT_FALSE(filter.update(3000.0f, 9ms));
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, *filter.value());
    feed(filter, 1100.0f, 10ms + kVisit);
    feed(reference, 1100.0f, 10ms + kVisit);
    TEST_ASSERT_EQUAL_FLOAT(*reference.value(), *filter.value());
}

void test_out_of_order_right_after_the_first_sample() {
    OneEuroFilter filter;
    feed(filter, 1000.0f, 10ms);
    TEST_ASSERT_FALSE(filter.update(2000.0f, 10ms));
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, *filter.value());
}

void test_very_short_gap_stays_finite_and_between_the_samples() {
    OneEuroFilter filter;
    feed(filter, 1000.0f, 10ms);
    feed(filter, 2000.0f, 10ms + 1us);
    const float value = *filter.value();
    TEST_ASSERT_FLOAT_IS_DETERMINATE(value);
    TEST_ASSERT_TRUE(value >= 1000.0f && value <= 2000.0f);
}

void test_very_long_gap_jumps_to_the_new_sample() {
    OneEuroFilter filter;
    feed(filter, 1000.0f, 10ms);
    feed(filter, 2000.0f, 10s);
    const float value = *filter.value();
    TEST_ASSERT_FLOAT_IS_DETERMINATE(value);
    TEST_ASSERT_FLOAT_WITHIN(20.0f, 2000.0f, value);  // 10 s is ~60 time constants at 1 Hz
}

void test_works_after_hours_of_uptime() {
    OneEuroFilter early;
    OneEuroFilter late;
    const Micros offset = 100h;
    for (Micros t = 0us; t < 200ms; t += kVisit) {
        const float sample = t < 100ms ? 1000.0f : 2000.0f;
        feed(early, sample, t);
        feed(late, sample, offset + t);
    }
    TEST_ASSERT_EQUAL_FLOAT(*early.value(), *late.value());  // only time differences matter
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_before_first_sample);
    RUN_TEST(test_first_sample_is_taken_as_it_is);
    RUN_TEST(test_constant_input_stays_exactly_constant);
    RUN_TEST(test_noise_at_rest_is_damped);
    RUN_TEST(test_fast_movement_follows_with_little_lag);
    RUN_TEST(test_slow_movement_is_smoothed_more_than_fast);
    RUN_TEST(test_result_does_not_depend_on_the_sample_rate);
    RUN_TEST(test_out_of_order_sample_is_refused_and_changes_nothing);
    RUN_TEST(test_out_of_order_right_after_the_first_sample);
    RUN_TEST(test_very_short_gap_stays_finite_and_between_the_samples);
    RUN_TEST(test_very_long_gap_jumps_to_the_new_sample);
    RUN_TEST(test_works_after_hours_of_uptime);
    return UNITY_END();
}
