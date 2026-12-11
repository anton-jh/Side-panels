#include <unity.h>

#include <chrono>
#include <cstdint>

#include "scanner_watchdog.h"

namespace {

using std::chrono::milliseconds;

constexpr Micros ms(int64_t value) { return milliseconds{value}; }

void test_first_update_is_live() {
    ScannerWatchdog watchdog;
    TEST_ASSERT_TRUE(watchdog.update(0, ms(1000)));
    TEST_ASSERT_FALSE(watchdog.stalled());
    TEST_ASSERT_EQUAL_UINT32(0, watchdog.stallCount());

    ScannerWatchdog running;
    TEST_ASSERT_TRUE(running.update(1234, ms(0)));
}

void test_live_while_the_sequence_moves() {
    ScannerWatchdog watchdog;
    for (uint32_t i = 0; i < 1000; ++i) {
        TEST_ASSERT_TRUE(watchdog.update(i, ms(i * 10)));
    }
    TEST_ASSERT_EQUAL_UINT32(0, watchdog.stallCount());
}

void test_stalls_after_the_timeout() {
    ScannerWatchdog watchdog;
    watchdog.update(5, ms(100));
    TEST_ASSERT_TRUE(watchdog.update(5, ms(150)));                // exactly the timeout
    TEST_ASSERT_FALSE(watchdog.update(5, ms(150) + Micros{1}));  // past it
    TEST_ASSERT_TRUE(watchdog.stalled());
    TEST_ASSERT_EQUAL_UINT32(1, watchdog.stallCount());
}

void test_one_stall_counts_once() {
    ScannerWatchdog watchdog;
    watchdog.update(5, ms(0));
    for (int64_t t = 51; t < 5000; t += 7) {
        TEST_ASSERT_FALSE(watchdog.update(5, ms(t)));
    }
    TEST_ASSERT_EQUAL_UINT32(1, watchdog.stallCount());
}

void test_live_again_when_the_sequence_resumes() {
    ScannerWatchdog watchdog;
    watchdog.update(5, ms(0));
    TEST_ASSERT_FALSE(watchdog.update(5, ms(60)));
    TEST_ASSERT_TRUE(watchdog.update(6, ms(61)));
    TEST_ASSERT_FALSE(watchdog.stalled());
    TEST_ASSERT_TRUE(watchdog.update(7, ms(62)));

    TEST_ASSERT_FALSE(watchdog.update(7, ms(200)));  // a second stall
    TEST_ASSERT_EQUAL_UINT32(2, watchdog.stallCount());
}

void test_scanner_that_never_publishes_stalls() {
    ScannerWatchdog watchdog;
    TEST_ASSERT_TRUE(watchdog.update(0, ms(300)));
    TEST_ASSERT_TRUE(watchdog.update(0, ms(350)));
    TEST_ASSERT_FALSE(watchdog.update(0, ms(351)));
    TEST_ASSERT_EQUAL_UINT32(1, watchdog.stallCount());
}

void test_sequence_wrap_is_a_change() {
    ScannerWatchdog watchdog;
    watchdog.update(UINT32_MAX, ms(0));
    TEST_ASSERT_TRUE(watchdog.update(0, ms(40)));
    TEST_ASSERT_TRUE(watchdog.update(1, ms(80)));
    TEST_ASSERT_EQUAL_UINT32(0, watchdog.stallCount());
}

void test_custom_timeout() {
    ScannerWatchdog watchdog{ms(5)};
    watchdog.update(1, ms(0));
    TEST_ASSERT_TRUE(watchdog.update(1, ms(5)));
    TEST_ASSERT_FALSE(watchdog.update(1, ms(6)));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_update_is_live);
    RUN_TEST(test_live_while_the_sequence_moves);
    RUN_TEST(test_stalls_after_the_timeout);
    RUN_TEST(test_one_stall_counts_once);
    RUN_TEST(test_live_again_when_the_sequence_resumes);
    RUN_TEST(test_scanner_that_never_publishes_stalls);
    RUN_TEST(test_sequence_wrap_is_a_change);
    RUN_TEST(test_custom_timeout);
    return UNITY_END();
}
