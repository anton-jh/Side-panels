#include <unity.h>

#include <array>
#include <string>

#include "../support/string_out.h"
#include "analog_stats.h"
#include "analog_view.h"

namespace {

void test_empty_window_is_all_zero() {
    const AnalogStats stats;
    TEST_ASSERT_EQUAL(0, stats.count());
    TEST_ASSERT_EQUAL(0, stats.min());
    TEST_ASSERT_EQUAL(0, stats.max());
    TEST_ASSERT_EQUAL(0, stats.peakToPeak());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, stats.mean());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, stats.stddev());
}

void test_single_reading() {
    AnalogStats stats;
    stats.add(1234);
    TEST_ASSERT_EQUAL(1, stats.count());
    TEST_ASSERT_EQUAL(1234, stats.min());
    TEST_ASSERT_EQUAL(1234, stats.max());
    TEST_ASSERT_EQUAL(0, stats.peakToPeak());
    TEST_ASSERT_EQUAL_FLOAT(1234.0f, stats.mean());
    TEST_ASSERT_EQUAL_FLOAT(0.0f, stats.stddev());
}

void test_min_max_mean_and_stddev() {
    AnalogStats stats;
    for (const uint16_t mv : {2, 4, 4, 4, 5, 5, 7, 9}) {
        stats.add(mv);
    }
    TEST_ASSERT_EQUAL(8, stats.count());
    TEST_ASSERT_EQUAL(2, stats.min());
    TEST_ASSERT_EQUAL(9, stats.max());
    TEST_ASSERT_EQUAL(7, stats.peakToPeak());
    TEST_ASSERT_EQUAL_FLOAT(5.0f, stats.mean());
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 2.0f, stats.stddev());
}

void test_small_noise_on_a_large_value_keeps_its_precision() {
    AnalogStats stats;
    for (int i = 0; i < 5000; ++i) {
        stats.add(i % 2 == 0 ? 3099 : 3101);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3100.0f, stats.mean());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, stats.stddev());
}

void test_full_scale_range() {
    AnalogStats stats;
    stats.add(0);
    stats.add(UINT16_MAX);
    TEST_ASSERT_EQUAL(0, stats.min());
    TEST_ASSERT_EQUAL(UINT16_MAX, stats.max());
    TEST_ASSERT_EQUAL(UINT16_MAX, stats.peakToPeak());
}

void test_assigning_a_new_window_clears_it() {
    AnalogStats stats;
    stats.add(100);
    stats = AnalogStats{};
    stats.add(50);
    TEST_ASSERT_EQUAL(1, stats.count());
    TEST_ASSERT_EQUAL(50, stats.min());
    TEST_ASSERT_EQUAL(50, stats.max());
}

void test_readings_view_lists_channels_with_j5_pins() {
    StringOut out;
    printAnalogReadings({0, 1, 22, 333, 3100, 5, 6, 7}, out);
    TEST_ASSERT_EQUAL_STRING("ch  j5  mv\n"
                             "0   8   0\n"
                             "1   7   1\n"
                             "2   6   22\n"
                             "3   5   333\n"
                             "4   4   3100\n"
                             "5   3   5\n"
                             "6   2   6\n"
                             "7   1   7\n",
                             out.text.c_str());
}

void test_stats_view_rows() {
    std::array<AnalogStats, kNumAnalog> stats{};
    for (const uint16_t mv : {2, 4, 4, 4, 5, 5, 7, 9}) {
        stats[0].add(mv);
    }
    stats[7].add(3100);
    stats[7].add(3103);
    StringOut out;
    printAnalogStats(stats, out);
    TEST_ASSERT_EQUAL_STRING("ch  j5  mean  min   max   pp    sd     n\n"
                             "0   8   5     2     9     7       2.0  8\n"
                             "1   7   0     0     0     0       0.0  0\n"
                             "2   6   0     0     0     0       0.0  0\n"
                             "3   5   0     0     0     0       0.0  0\n"
                             "4   4   0     0     0     0       0.0  0\n"
                             "5   3   0     0     0     0       0.0  0\n"
                             "6   2   0     0     0     0       0.0  0\n"
                             "7   1   3102  3100  3103  3       1.5  2\n",
                             out.text.c_str());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_empty_window_is_all_zero);
    RUN_TEST(test_single_reading);
    RUN_TEST(test_min_max_mean_and_stddev);
    RUN_TEST(test_small_noise_on_a_large_value_keeps_its_precision);
    RUN_TEST(test_full_scale_range);
    RUN_TEST(test_assigning_a_new_window_clears_it);
    RUN_TEST(test_readings_view_lists_channels_with_j5_pins);
    RUN_TEST(test_stats_view_rows);
    return UNITY_END();
}
