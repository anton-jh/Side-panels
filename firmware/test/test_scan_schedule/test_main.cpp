#include <unity.h>

#include <array>
#include <cstdint>
#include <optional>

#include "scan_schedule.h"

using namespace std::chrono_literals;

namespace {

constexpr Micros kStart = 5000us;
// The tests are written for this timing, not for the defaults.
constexpr ScanTiming kTiming{.tick = 100us, .ticksPerSlot = 3};

// A schedule whose clock has been started at kStart.
ScanSchedule started(ScanTiming timing = kTiming) {
    ScanSchedule schedule(timing);
    schedule.poll(kStart);
    return schedule;
}

void test_first_poll_only_starts_the_clock() {
    ScanSchedule schedule{kTiming};
    TEST_ASSERT_FALSE(schedule.poll(kStart).has_value());
    TEST_ASSERT_FALSE(schedule.poll(kStart + 99us).has_value());
    const std::optional<ScanTick> tick = schedule.poll(kStart + 100us);
    TEST_ASSERT_TRUE(tick.has_value());
    TEST_ASSERT_TRUE(tick->channel == ScanSchedule::firstChannel());
    TEST_ASSERT_EQUAL_UINT32(0, schedule.overruns());
}

void test_one_tick_per_period() {
    ScanSchedule schedule = started();
    TEST_ASSERT_TRUE(schedule.poll(kStart + 100us).has_value());
    TEST_ASSERT_FALSE(schedule.poll(kStart + 100us).has_value());
    TEST_ASSERT_FALSE(schedule.poll(kStart + 199us).has_value());
    TEST_ASSERT_TRUE(schedule.poll(kStart + 200us).has_value());
}

void test_channels_in_gray_order_three_reads_each() {
    constexpr std::array<uint8_t, 8> kOrder = {0, 1, 3, 2, 6, 7, 5, 4};
    ScanSchedule schedule = started();
    Micros now = kStart;
    for (int frame = 0; frame < 2; ++frame) {
        for (std::size_t slot = 0; slot < kOrder.size(); ++slot) {
            for (int read = 0; read < 3; ++read) {
                now += 100us;
                const std::optional<ScanTick> tick = schedule.poll(now);
                TEST_ASSERT_TRUE(tick.has_value());
                TEST_ASSERT_EQUAL_UINT8(kOrder[slot], tick->channel.value);
                TEST_ASSERT_EQUAL(read == 2, tick->lastInSlot);
                TEST_ASSERT_EQUAL_UINT8(kOrder[(slot + 1) % kOrder.size()], tick->next.value);
            }
        }
    }
}

void test_phase_follows_addr2() {
    for (uint8_t channel = 0; channel < 8; ++channel) {
        const RotaryPhase expected = channel < 4 ? RotaryPhase::One : RotaryPhase::Two;
        TEST_ASSERT_TRUE(phaseOf(MuxChannel{channel}) == expected);
    }
    const ScanTick tick{MuxChannel{6}, false, MuxChannel{7}};
    TEST_ASSERT_TRUE(tick.phase() == RotaryPhase::Two);
}

void test_small_lateness_stays_on_the_grid() {
    ScanSchedule schedule = started();
    TEST_ASSERT_TRUE(schedule.poll(kStart + 130us).has_value());  // 30 µs late
    TEST_ASSERT_FALSE(schedule.poll(kStart + 199us).has_value());
    TEST_ASSERT_TRUE(schedule.poll(kStart + 200us).has_value());  // not 230
    TEST_ASSERT_TRUE(schedule.poll(kStart + 399us).has_value());  // 99 µs late: still no overrun
    TEST_ASSERT_EQUAL_UINT32(0, schedule.overruns());
}

void test_overrun_skips_ahead_without_catching_up() {
    ScanSchedule schedule = started();
    const std::optional<ScanTick> first = schedule.poll(kStart + 100us);

    // The next tick was due at 200; it starts a whole period late.
    const std::optional<ScanTick> late = schedule.poll(kStart + 300us);
    TEST_ASSERT_TRUE(late.has_value());
    TEST_ASSERT_EQUAL_UINT32(1, schedule.overruns());

    // No burst of missed ticks: the clock restarted from 300.
    TEST_ASSERT_FALSE(schedule.poll(kStart + 300us).has_value());
    TEST_ASSERT_FALSE(schedule.poll(kStart + 399us).has_value());
    const std::optional<ScanTick> after = schedule.poll(kStart + 400us);
    TEST_ASSERT_TRUE(after.has_value());

    // The sequence just continues: read 1, 2, 3 of slot 0, then channel 1.
    TEST_ASSERT_FALSE(first->lastInSlot);
    TEST_ASSERT_FALSE(late->lastInSlot);
    TEST_ASSERT_TRUE(after->lastInSlot);
    TEST_ASSERT_EQUAL_UINT8(0, after->channel.value);
    TEST_ASSERT_EQUAL_UINT8(1, schedule.poll(kStart + 500us)->channel.value);
    TEST_ASSERT_EQUAL_UINT32(1, schedule.overruns());
}

void test_long_stall_counts_one_overrun() {
    ScanSchedule schedule = started();
    TEST_ASSERT_TRUE(schedule.poll(kStart + 100us + 50ms).has_value());
    TEST_ASSERT_EQUAL_UINT32(1, schedule.overruns());
    TEST_ASSERT_FALSE(schedule.poll(kStart + 150us + 50ms).has_value());
}

void test_custom_timing() {
    ScanSchedule schedule = started({.tick = 200us, .ticksPerSlot = 2});
    TEST_ASSERT_FALSE(schedule.poll(kStart + 100us).has_value());
    const std::optional<ScanTick> a = schedule.poll(kStart + 200us);
    const std::optional<ScanTick> b = schedule.poll(kStart + 400us);
    const std::optional<ScanTick> c = schedule.poll(kStart + 600us);
    TEST_ASSERT_FALSE(a->lastInSlot);
    TEST_ASSERT_TRUE(b->lastInSlot);
    TEST_ASSERT_EQUAL_UINT8(0, b->channel.value);
    TEST_ASSERT_EQUAL_UINT8(1, c->channel.value);
}

void test_works_after_hours_of_uptime() {
    constexpr Micros kLater = 30h;
    ScanSchedule schedule{kTiming};
    schedule.poll(kLater);
    TEST_ASSERT_TRUE(schedule.poll(kLater + 100us).has_value());
    TEST_ASSERT_FALSE(schedule.poll(kLater + 150us).has_value());
    TEST_ASSERT_EQUAL_UINT32(0, schedule.overruns());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_poll_only_starts_the_clock);
    RUN_TEST(test_one_tick_per_period);
    RUN_TEST(test_channels_in_gray_order_three_reads_each);
    RUN_TEST(test_phase_follows_addr2);
    RUN_TEST(test_small_lateness_stays_on_the_grid);
    RUN_TEST(test_overrun_skips_ahead_without_catching_up);
    RUN_TEST(test_long_stall_counts_one_overrun);
    RUN_TEST(test_custom_timing);
    RUN_TEST(test_works_after_hours_of_uptime);
    return UNITY_END();
}
