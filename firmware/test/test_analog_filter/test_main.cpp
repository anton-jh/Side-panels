#include <unity.h>

#include <cstddef>
#include <cstdint>

#include "analog_filter.h"

using namespace std::chrono_literals;

namespace {

constexpr Micros kVisit = 6400us;  // one mux visit per channel (~156 Hz, docs/scanner.md)

// Drives one filter visit by visit.
struct Channel {
    explicit Channel(AnalogFilterConfig config = {}) : filter(config) {}

    void visit(uint16_t millivolts) {
        filter.update(millivolts, now);
        now += kVisit;
    }

    // Feeds the value every visit for at least `duration`.
    void hold(uint16_t millivolts, Micros duration) {
        const Micros end = now + duration;
        while (now < end) {
            visit(millivolts);
        }
    }

    uint16_t value() const { return *filter.value(); }

    AnalogFilter filter;
    Micros now = 1000us;
};

// Deterministic integers in [-amplitude, +amplitude].
class Jitter {
public:
    int next(int amplitude) {
        state_ = state_ * 1664525u + 1013904223u;
        return static_cast<int>((state_ >> 16) % static_cast<uint32_t>(2 * amplitude + 1)) - amplitude;
    }

private:
    uint32_t state_ = 777;
};

void test_nothing_before_first_sample() {
    AnalogFilter filter;
    TEST_ASSERT_FALSE(filter.value().has_value());
}

void test_first_sample_is_published_as_it_is() {
    Channel channel;
    channel.visit(1234);
    TEST_ASSERT_EQUAL_UINT16(1234, channel.value());
}

void test_single_spike_is_removed() {
    Channel channel;
    channel.hold(1500, 1s);
    channel.visit(3300);
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
    channel.visit(1500);
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
    channel.hold(1500, 1s);
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
}

void test_step_comes_through_after_the_median_delay() {
    Channel channel;
    channel.hold(1500, 1s);
    channel.visit(2500);
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());  // median still 1500
    channel.visit(2500);
    TEST_ASSERT_TRUE(channel.value() > 1500);
    channel.hold(2500, 1s);
    TEST_ASSERT_UINT16_WITHIN(3, 2500, channel.value());
}

void test_jitter_within_hysteresis_never_changes_the_value() {
    Channel channel;
    channel.hold(1500, 1s);
    Jitter jitter;
    for (int i = 0; i < 2000; ++i) {  // ~13 s of +-2 mV
        channel.visit(static_cast<uint16_t>(1500 + jitter.next(2)));
        TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
    }
}

// ±3 mV: the visit-to-visit noise of a pot at rest on unit A (docs/analog_filter.md).
void test_measured_rest_noise_never_changes_the_value() {
    Channel channel;
    channel.hold(1500, 1s);
    Jitter jitter;
    for (int i = 0; i < 1560; ++i) {  // 10 s
        channel.visit(static_cast<uint16_t>(1500 + jitter.next(3)));
        TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
    }
}

void test_move_beyond_hysteresis_changes_the_value() {
    Channel channel;
    channel.hold(1500, 1s);
    channel.hold(1504, 2s);
    TEST_ASSERT_TRUE(channel.value() > 1500);
    TEST_ASSERT_UINT16_WITHIN(3, 1504, channel.value());
}

void test_slow_drift_ends_within_hysteresis_of_the_input() {
    Channel channel;
    channel.hold(1500, 1s);
    for (int i = 0; i <= 4000; ++i) {  // +100 mV over ~26 s
        channel.visit(static_cast<uint16_t>(1500 + i / 40));
    }
    channel.hold(1600, 2s);
    TEST_ASSERT_UINT16_WITHIN(3, 1600, channel.value());
}

void test_full_range_both_ways() {
    Channel channel;
    channel.hold(0, 500ms);
    TEST_ASSERT_EQUAL_UINT16(0, channel.value());
    channel.hold(3300, 2s);
    TEST_ASSERT_UINT16_WITHIN(3, 3300, channel.value());
    channel.hold(0, 2s);
    TEST_ASSERT_UINT16_WITHIN(3, 0, channel.value());
}

void test_custom_hysteresis() {
    Channel channel({.hysteresisMv = 10.0f});
    channel.hold(1500, 1s);
    channel.hold(1508, 2s);
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
    channel.hold(1520, 2s);
    TEST_ASSERT_UINT16_WITHIN(10, 1520, channel.value());
}

void test_out_of_order_samples_are_counted_and_change_nothing() {
    Channel channel;
    Channel reference;  // gets only the accepted samples
    const uint16_t visits[] = {1500, 1500, 2600, 1800, 2200, 3000, 2900};
    for (std::size_t i = 0; i < 4; ++i) {
        channel.visit(visits[i]);
        reference.visit(visits[i]);
    }
    const Micros last = channel.now - kVisit;
    channel.filter.update(3300, last);  // same time as the previous visit
    channel.filter.update(0, last - 1ms);
    TEST_ASSERT_EQUAL_UINT32(2, channel.filter.outOfOrderSamples());
    // The median of the next visits depends on what is in the window and in which slot.
    for (std::size_t i = 4; i < 7; ++i) {
        channel.visit(visits[i]);
        reference.visit(visits[i]);
        TEST_ASSERT_EQUAL_UINT16(reference.value(), channel.value());
    }
    TEST_ASSERT_EQUAL_UINT32(0, reference.filter.outOfOrderSamples());
}

void test_out_of_order_right_after_the_first_sample() {
    Channel channel;
    channel.filter.update(1500, channel.now);
    channel.filter.update(3000, channel.now);
    TEST_ASSERT_EQUAL_UINT32(1, channel.filter.outOfOrderSamples());
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
    channel.now += kVisit;
    channel.hold(1500, 500ms);
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
}

void test_move_of_exactly_the_hysteresis_never_changes_the_value() {
    Channel channel;
    channel.hold(1500, 1s);
    channel.hold(1503, 5s);  // the filtered value approaches 1503 but never exceeds 3 mV away
    TEST_ASSERT_EQUAL_UINT16(1500, channel.value());
}

void test_works_after_hours_of_uptime() {
    Channel channel;
    channel.now = 100h;
    channel.hold(1500, 1s);
    channel.hold(2000, 1s);
    TEST_ASSERT_UINT16_WITHIN(3, 2000, channel.value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_before_first_sample);
    RUN_TEST(test_first_sample_is_published_as_it_is);
    RUN_TEST(test_single_spike_is_removed);
    RUN_TEST(test_step_comes_through_after_the_median_delay);
    RUN_TEST(test_jitter_within_hysteresis_never_changes_the_value);
    RUN_TEST(test_measured_rest_noise_never_changes_the_value);
    RUN_TEST(test_move_beyond_hysteresis_changes_the_value);
    RUN_TEST(test_slow_drift_ends_within_hysteresis_of_the_input);
    RUN_TEST(test_full_range_both_ways);
    RUN_TEST(test_custom_hysteresis);
    RUN_TEST(test_out_of_order_samples_are_counted_and_change_nothing);
    RUN_TEST(test_out_of_order_right_after_the_first_sample);
    RUN_TEST(test_move_of_exactly_the_hysteresis_never_changes_the_value);
    RUN_TEST(test_works_after_hours_of_uptime);
    return UNITY_END();
}
