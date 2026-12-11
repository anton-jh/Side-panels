#include <unity.h>

#include <chrono>
#include <deque>
#include <optional>
#include <vector>

#include "scan_loop.h"

using namespace std::chrono_literals;

namespace {

constexpr ScannerWiring kWiring{.numModules = 2, .analog = {AnalogUse::Used}};

struct FakeHardware {
    Micros clock = 1000us;
    Micros readCost = 0us;
    RawChain chain = allInactive();
    std::deque<std::optional<uint16_t>> conversions;  // then 1000 when empty
    bool caliFails = false;
    std::optional<uint8_t> channel;
    std::vector<uint8_t> channelsSet;
    std::vector<uint8_t> conversionChannels;
    int ticksStarted = 0;

    static RawChain allInactive() {
        RawChain c{2};
        for (std::size_t i = 0; i < c.numBytes(); ++i) {
            c.setByte(i, 0xFF);
        }
        return c;
    }

    Micros now() { return clock; }
    void tickStarted() { ++ticksStarted; }
    RawChain readChain() {
        clock += readCost;
        return chain;
    }
    std::optional<uint16_t> convert() {
        conversionChannels.push_back(channel.value_or(255));
        if (conversions.empty()) {
            return uint16_t{1000};
        }
        const std::optional<uint16_t> next = conversions.front();
        conversions.pop_front();
        return next;
    }
    std::optional<uint16_t> toMillivolts(uint16_t raw) {
        if (caliFails) {
            return std::nullopt;
        }
        return raw;  // 1 count = 1 mV keeps the tests readable
    }
    void setChannel(MuxChannel c) {
        channel = c.value;
        channelsSet.push_back(c.value);
    }
};

static_assert(ScanHardware<FakeHardware>);

constexpr Micros kTick = ScanTiming{}.tick;

struct Fixture {
    FakeHardware hw;
    ScanLoop<FakeHardware> loop{hw, kWiring};
    int published = 0;

    Fixture() {
        loop.begin();
        loop.poll();  // starts the schedule's clock
    }

    // Advances one tick period and polls once.
    bool tick() {
        hw.clock += kTick;
        const bool p = loop.poll();
        published += p ? 1 : 0;
        return p;
    }

    void ticks(int n) {
        for (int i = 0; i < n; ++i) {
            tick();
        }
    }
};

void test_begin_sets_the_first_channel_and_first_poll_only_starts_the_clock() {
    FakeHardware hw;
    ScanLoop<FakeHardware> loop{hw, kWiring};
    loop.begin();
    TEST_ASSERT_EQUAL_UINT8(0, *hw.channel);
    TEST_ASSERT_FALSE(loop.poll());
    TEST_ASSERT_EQUAL(0, hw.ticksStarted);
    TEST_ASSERT_EQUAL_UINT32(0, loop.snapshot().stats.ticks);
}

void test_nothing_happens_between_ticks() {
    Fixture f;
    f.hw.clock += kTick - 1us;
    f.loop.poll();
    TEST_ASSERT_EQUAL(0, f.hw.ticksStarted);
    f.hw.clock += 1us;
    f.loop.poll();
    TEST_ASSERT_EQUAL(1, f.hw.ticksStarted);
}

void test_four_conversions_per_channel_then_switch_in_gray_order() {
    Fixture f;
    f.ticks(32);
    const std::vector<uint8_t> expectedSet{0, 1, 3, 2, 6, 7, 5, 4, 0};
    TEST_ASSERT_EQUAL(expectedSet.size(), f.hw.channelsSet.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expectedSet.data(), f.hw.channelsSet.data(), expectedSet.size());
    for (std::size_t i = 0; i < f.hw.conversionChannels.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT8(ScanSchedule::kChannelOrder[i / 4].value, f.hw.conversionChannels[i]);
    }
}

void test_visit_is_the_rounded_average_of_its_conversions() {
    Fixture f;
    f.hw.conversions = {1000, 1001, 1002, 1003};
    f.ticks(4);
    TEST_ASSERT_EQUAL_UINT16(1002, f.loop.snapshot().visitMv[0]);
    TEST_ASSERT_EQUAL_UINT32(1, f.loop.snapshot().visits[0]);
    TEST_ASSERT_EQUAL_UINT32(0, f.loop.snapshot().visits[1]);
}

void test_failed_conversion_is_left_out_and_counted() {
    Fixture f;
    f.hw.conversions = {2000, std::nullopt, 2000, 2003};
    f.ticks(4);
    TEST_ASSERT_EQUAL_UINT16(2001, f.loop.snapshot().visitMv[0]);
    TEST_ASSERT_EQUAL_UINT32(1, f.loop.snapshot().stats.adcErrors);
}

void test_visit_with_no_good_conversion_is_dropped() {
    Fixture f;
    f.hw.conversions = {std::nullopt, std::nullopt, std::nullopt, std::nullopt};
    f.ticks(4);
    TEST_ASSERT_EQUAL_UINT32(0, f.loop.snapshot().visits[0]);
    TEST_ASSERT_EQUAL_UINT32(4, f.loop.snapshot().stats.adcErrors);
    TEST_ASSERT_EQUAL_UINT8(1, *f.hw.channel);  // the mux still moves on
}

void test_failed_mv_conversion_drops_the_visit_and_is_counted() {
    Fixture f;
    f.hw.caliFails = true;
    f.ticks(4);
    TEST_ASSERT_EQUAL_UINT32(0, f.loop.snapshot().visits[0]);
    TEST_ASSERT_EQUAL_UINT32(1, f.loop.snapshot().stats.adcErrors);
}

void test_next_visit_starts_from_zero() {
    Fixture f;
    f.hw.conversions = {4000, 4000, 4000, 4000, 10, 10, 10, 10};
    f.ticks(8);
    TEST_ASSERT_EQUAL_UINT16(4000, f.loop.snapshot().visitMv[0]);
    TEST_ASSERT_EQUAL_UINT16(10, f.loop.snapshot().visitMv[1]);
}

void test_publishes_on_the_first_tick_of_each_slot() {
    Fixture f;
    TEST_ASSERT_EQUAL_UINT32(0, f.loop.snapshot().sequence);
    TEST_ASSERT_TRUE(f.tick());
    const Micros firstTick = f.hw.clock;
    TEST_ASSERT_EQUAL_UINT32(1, f.loop.snapshot().sequence);
    TEST_ASSERT_TRUE(f.loop.snapshot().at == firstTick);
    for (int i = 2; i <= 4; ++i) {
        TEST_ASSERT_FALSE(f.tick());  // the 4th tick finishes the visit and switches the mux
    }
    TEST_ASSERT_TRUE(f.tick());  // first tick of the next slot, with the finished visit in it
    TEST_ASSERT_EQUAL_UINT32(2, f.loop.snapshot().sequence);
    TEST_ASSERT_EQUAL_UINT32(1, f.loop.snapshot().visits[0]);
    f.ticks(11);
    TEST_ASSERT_EQUAL(4, f.published);
    TEST_ASSERT_EQUAL_UINT32(4, f.loop.snapshot().sequence);
    TEST_ASSERT_EQUAL_UINT32(16, f.loop.snapshot().stats.ticks);
    TEST_ASSERT_TRUE(f.loop.snapshot().stats.firstTickAt == firstTick);
}

void test_tail_errors_are_counted_per_read() {
    Fixture f;
    f.hw.chain.setByte(3, 0x00);
    f.ticks(5);
    TEST_ASSERT_EQUAL_UINT32(5, f.loop.snapshot().stats.tailErrors);
    TEST_ASSERT_EQUAL_HEX8(0x00, f.loop.snapshot().chain.byte(3));
}

void test_good_chain_has_no_tail_errors() {
    Fixture f;
    f.ticks(5);
    TEST_ASSERT_EQUAL_UINT32(0, f.loop.snapshot().stats.tailErrors);
    TEST_ASSERT_TRUE(f.loop.snapshot().chain.tailOk());
}

void test_overrun_is_counted_in_stats_and_state() {
    Fixture f;
    f.tick();
    f.hw.clock += 3 * kTick;
    f.loop.poll();
    f.ticks(3);
    TEST_ASSERT_EQUAL_UINT32(1, f.loop.snapshot().stats.overruns);
    TEST_ASSERT_EQUAL_UINT16(1, f.loop.snapshot().state.diagnostics.scanOverruns);
}

void test_longest_tick_is_tracked() {
    Fixture f;
    f.hw.readCost = 50us;
    f.tick();
    f.hw.readCost = 120us;
    f.tick();
    f.hw.readCost = 30us;
    f.tick();
    TEST_ASSERT_EQUAL_UINT32(120, f.loop.snapshot().stats.longestTickUs);
}

// Each fake tick takes 230 µs here (200 µs period + 30 µs read), so 5000 ticks are 1.15 s.
void test_recent_longest_tick_covers_the_last_whole_second() {
    Fixture f;
    f.hw.readCost = 120us;
    f.tick();
    f.hw.readCost = 30us;
    f.ticks(100);
    TEST_ASSERT_EQUAL_UINT32(0, f.loop.snapshot().stats.recentLongestTickUs);  // no whole second yet
    f.ticks(4900);
    TEST_ASSERT_EQUAL_UINT32(120, f.loop.snapshot().stats.recentLongestTickUs);
    f.ticks(5000);
    TEST_ASSERT_EQUAL_UINT32(30, f.loop.snapshot().stats.recentLongestTickUs);
    TEST_ASSERT_EQUAL_UINT32(120, f.loop.snapshot().stats.longestTickUs);
}

void test_state_carries_debounced_inputs_and_analog() {
    Fixture f;
    f.hw.chain.setByte(0, 0x7F);  // M1 pin 1 active
    f.hw.conversions = {1500, 1500, 1500, 1500};
    f.ticks(500);  // 100 ms: debounced and ready
    const InputState& state = f.loop.snapshot().state;
    TEST_ASSERT_TRUE(state.ready);
    TEST_ASSERT_EQUAL_UINT8(2, state.numModules);
    TEST_ASSERT_EQUAL_HEX8(0x80, state.board[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, state.board[1]);
    TEST_ASSERT_TRUE(state.analogMv[0] > 0);
    TEST_ASSERT_EQUAL_UINT16(0, state.analogMv[1]);  // unused channel
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_begin_sets_the_first_channel_and_first_poll_only_starts_the_clock);
    RUN_TEST(test_nothing_happens_between_ticks);
    RUN_TEST(test_four_conversions_per_channel_then_switch_in_gray_order);
    RUN_TEST(test_visit_is_the_rounded_average_of_its_conversions);
    RUN_TEST(test_failed_conversion_is_left_out_and_counted);
    RUN_TEST(test_visit_with_no_good_conversion_is_dropped);
    RUN_TEST(test_failed_mv_conversion_drops_the_visit_and_is_counted);
    RUN_TEST(test_next_visit_starts_from_zero);
    RUN_TEST(test_publishes_on_the_first_tick_of_each_slot);
    RUN_TEST(test_tail_errors_are_counted_per_read);
    RUN_TEST(test_good_chain_has_no_tail_errors);
    RUN_TEST(test_overrun_is_counted_in_stats_and_state);
    RUN_TEST(test_longest_tick_is_tracked);
    RUN_TEST(test_recent_longest_tick_covers_the_last_whole_second);
    RUN_TEST(test_state_carries_debounced_inputs_and_analog);
    return UNITY_END();
}
