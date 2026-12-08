#include <unity.h>

#include <array>
#include <cstdint>
#include <vector>

#include "rotary12.h"

using namespace std::chrono_literals;

namespace {

constexpr Micros kFrame = 2400us;  // one complete phase-1 + phase-2 pair (FIRMWARE_PLAN.md §4.2)

// The truth table from FIRMWARE_PLAN.md §5.3, typed in again so the decoder's copy is checked
// against it. "pin1 ... pin6", 1 = high.
constexpr uint8_t bits(const char* pins) {
    uint8_t value = 0;
    for (uint8_t i = 0; i < 6; ++i) {
        if (pins[i] == '1') value = static_cast<uint8_t>(value | (1u << i));
    }
    return value;
}

constexpr std::array<Rotary12Sample, 12> kPlanTable = {{
    {bits("111110"), bits("011110")},  //  1
    {bits("111101"), bits("011101")},  //  2
    {bits("111011"), bits("011011")},  //  3
    {bits("110111"), bits("010111")},  //  4
    {bits("101111"), bits("001111")},  //  5
    {bits("011111"), bits("011111")},  //  6
    {bits("111111"), bits("011110")},  //  7
    {bits("111111"), bits("011101")},  //  8
    {bits("111111"), bits("011011")},  //  9
    {bits("111111"), bits("010111")},  // 10
    {bits("111111"), bits("001111")},  // 11
    {bits("111111"), bits("011111")},  // 12
}};

// Code of position 1..12 as numbered on the switch.
Rotary12Sample code(int position) {
    return kPlanTable[static_cast<std::size_t>(position - 1)];
}

// Phase 1 of one position combined with phase 2 of another: what the decoder sees when the
// contacts change between the two phase samples.
Rotary12Sample mix(int phase1Position, int phase2Position) {
    return {code(phase1Position).phase1, code(phase2Position).phase2};
}

constexpr Rotary12Sample kGarbage{bits("111100"), bits("011100")};  // two contacts at once
constexpr Rotary12Sample kOtherGarbage{bits("000000"), bits("000000")};

// Drives a decoder frame by frame and records every accepted position (1..12).
struct Bench {
    explicit Bench(Rotary12Timing timing = {}) : rotary(timing) {}

    void frame(Rotary12Sample sample) {
        const auto before = rotary.position();
        rotary.update(sample, now);
        const auto after = rotary.position();
        if (after != before) {
            history.push_back(*after + 1);
        }
        now += kFrame;
    }

    // Feeds the sample every frame for at least `duration`.
    void hold(Rotary12Sample sample, Micros duration) {
        const Micros end = now + duration;
        while (now < end) {
            frame(sample);
        }
    }

    void hold(int position, Micros duration) { hold(code(position), duration); }

    // Starts at a settled position with an empty history.
    void settleAt(int position) {
        hold(position, 25ms);
        TEST_ASSERT_EQUAL(position, current());
        history.clear();
    }

    int current() const { return rotary.position() ? *rotary.position() + 1 : 0; }  // 0 = unknown

    Rotary12 rotary;
    Micros now = 1000us;
    std::vector<int> history;
};

void assertHistory(const std::vector<int>& expected, const std::vector<int>& actual) {
    TEST_ASSERT_EQUAL_size_t(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        TEST_ASSERT_EQUAL(expected[i], actual[i]);
    }
}

// ---------------------------------------------------------------- table

void test_table_matches_plan() {
    for (int p = 1; p <= 12; ++p) {
        const auto decoded = Rotary12::decode(code(p));
        TEST_ASSERT_TRUE(decoded.has_value());
        TEST_ASSERT_EQUAL(p - 1, *decoded);
    }
}

void test_only_twelve_of_all_codes_are_valid() {
    int valid = 0;
    for (unsigned p1 = 0; p1 < 64; ++p1) {
        for (unsigned p2 = 0; p2 < 64; ++p2) {
            if (Rotary12::decode({static_cast<uint8_t>(p1), static_cast<uint8_t>(p2)})) ++valid;
        }
    }
    TEST_ASSERT_EQUAL(12, valid);
}

// Every way two physically neighbouring contact states can mix across the two phases. The 12 <-> 1
// boundary has an extra state in between (pin 1 alone, the code of position 6). Only the two mixes
// known from the plan may give a valid code of a third position.
void test_phase_mixes_give_only_the_two_known_artefacts() {
    struct Pair { int a, b; };
    std::vector<Pair> neighbours;
    for (int p = 1; p <= 12; ++p) neighbours.push_back({p, p % 12 + 1});
    neighbours.push_back({12, 6});
    neighbours.push_back({6, 1});

    std::vector<Pair> artefacts;  // {phase-1 position, phase-2 position} -> third position
    for (const Pair n : neighbours) {
        for (const Pair order : {Pair{n.a, n.b}, Pair{n.b, n.a}}) {
            const auto decoded = Rotary12::decode(mix(order.a, order.b));
            if (!decoded) continue;
            const int position = *decoded + 1;
            if (position != order.a && position != order.b) {
                artefacts.push_back(order);
                TEST_ASSERT_EQUAL(order.a == 7 ? 12 : 7, position);
            }
        }
    }
    TEST_ASSERT_EQUAL_size_t(2, artefacts.size());
    TEST_ASSERT_EQUAL(7, artefacts[0].a);   // 6 <-> 7: phase 1 of 7 + phase 2 of 6 = 12
    TEST_ASSERT_EQUAL(6, artefacts[0].b);
    TEST_ASSERT_EQUAL(12, artefacts[1].a);  // 12 <-> 1: phase 1 of 12 + phase 2 of 1 = 7
    TEST_ASSERT_EQUAL(1, artefacts[1].b);
}

// ---------------------------------------------------------------- boot

void test_unknown_before_first_update() {
    Rotary12 rotary;
    TEST_ASSERT_FALSE(rotary.position().has_value());
    TEST_ASSERT_FALSE(rotary.sample().has_value());
}

void test_first_reading_after_boot_uses_short_stable_time() {
    Rotary12 rotary;
    rotary.update(code(9), 0us);
    rotary.update(code(9), 19999us);
    TEST_ASSERT_FALSE(rotary.position().has_value());
    rotary.update(code(9), 20000us);
    TEST_ASSERT_EQUAL(8, *rotary.position());
}

void test_garbage_at_boot_stays_unknown() {
    Bench bench;
    bench.hold(kGarbage, 2000ms);
    TEST_ASSERT_EQUAL(0, bench.current());
    TEST_ASSERT_EQUAL_UINT32(1, bench.rotary.invalidCodes());
    bench.hold(4, 25ms);
    TEST_ASSERT_EQUAL(4, bench.current());
}

// ---------------------------------------------------------------- adjacent moves

void test_adjacent_move_after_stable_time() {
    Rotary12 rotary;
    rotary.update(code(3), 0us);
    rotary.update(code(3), 20ms);
    rotary.update(code(4), 100ms);
    rotary.update(code(4), 119999us);
    TEST_ASSERT_EQUAL(2, *rotary.position());
    rotary.update(code(4), 120ms);
    TEST_ASSERT_EQUAL(3, *rotary.position());
}

void test_adjacent_across_12_and_1_both_ways() {
    Bench bench;
    bench.settleAt(12);
    bench.hold(1, 25ms);
    bench.hold(12, 25ms);
    bench.hold(11, 25ms);
    assertHistory({1, 12, 11}, bench.history);
}

void test_chatter_between_adjacent_positions_gives_one_change() {
    Bench bench;
    bench.settleAt(3);
    // 3 -> 4 with the reading flipping back and forth, then garbage, before it settles.
    const int chatter[] = {4, 3, 4, 4, 3, 4, 3, 3, 4};
    for (const int p : chatter) bench.frame(code(p));
    bench.frame(kGarbage);
    bench.hold(4, 100ms);
    assertHistory({4}, bench.history);
}

void test_slow_turn_with_long_chatter_never_goes_back() {
    Bench bench;
    bench.settleAt(5);
    for (int i = 0; i < 20; ++i) {  // ~190 ms of 5/6 chatter, each run shorter than 20 ms
        bench.hold(i % 2 == 0 ? 6 : 5, 7ms);
        bench.frame(kGarbage);
    }
    bench.hold(6, 30ms);
    assertHistory({6}, bench.history);
}

// ---------------------------------------------------------------- invalid codes

void test_garbage_never_becomes_a_position_and_keeps_the_last_one() {
    Bench bench;
    bench.settleAt(3);
    bench.hold(kGarbage, 500ms);
    TEST_ASSERT_EQUAL(3, bench.current());
    bench.hold(kOtherGarbage, 500ms);
    TEST_ASSERT_EQUAL(3, bench.current());
    TEST_ASSERT_TRUE(bench.history.empty());
}

void test_garbage_restarts_the_stable_time() {
    Bench bench;
    bench.settleAt(3);
    bench.hold(4, 15ms);
    bench.frame(kGarbage);
    bench.hold(4, 15ms);
    TEST_ASSERT_EQUAL(3, bench.current());
    bench.hold(4, 10ms);
    TEST_ASSERT_EQUAL(4, bench.current());
}

void test_each_run_of_an_invalid_code_counts_once() {
    Bench bench;
    bench.settleAt(3);
    bench.hold(kGarbage, 10ms);   // 1
    bench.hold(3, 10ms);
    bench.frame(kGarbage);        // 2
    bench.frame(kOtherGarbage);   // 3
    bench.hold(kOtherGarbage, 10ms);
    TEST_ASSERT_EQUAL_UINT32(3, bench.rotary.invalidCodes());
    TEST_ASSERT_TRUE(bench.rotary.sample() == kOtherGarbage);
}

// ---------------------------------------------------------------- non-adjacent codes

void test_position_6_contact_state_between_12_and_1_is_not_accepted() {
    Bench bench;
    bench.settleAt(12);
    bench.hold(6, 900ms);  // a slow turn resting halfway between 12 and 1
    TEST_ASSERT_EQUAL(12, bench.current());
    bench.hold(1, 25ms);
    TEST_ASSERT_EQUAL(1, bench.current());

    bench.hold(6, 900ms);  // and back
    bench.hold(12, 25ms);
    assertHistory({1, 12}, bench.history);
}

void test_phase_mix_between_6_and_7_is_not_accepted() {
    TEST_ASSERT_EQUAL(11, *Rotary12::decode(mix(7, 6)));  // looks like position 12
    Bench bench;
    bench.settleAt(6);
    bench.frame(mix(7, 6));
    bench.hold(7, 25ms);
    bench.frame(mix(7, 6));
    bench.hold(6, 25ms);
    assertHistory({7, 6}, bench.history);
}

void test_phase_mix_between_12_and_1_is_not_accepted() {
    TEST_ASSERT_EQUAL(6, *Rotary12::decode(mix(12, 1)));  // looks like position 7
    Bench bench;
    bench.settleAt(12);
    bench.frame(mix(12, 1));
    bench.hold(1, 25ms);
    bench.frame(mix(12, 1));
    bench.hold(12, 25ms);
    assertHistory({1, 12}, bench.history);
}

void test_real_two_step_skip_is_accepted_after_the_jump_time() {
    Rotary12 rotary;
    rotary.update(code(3), 0us);
    rotary.update(code(3), 20ms);
    rotary.update(code(5), 100ms);
    rotary.update(code(5), 1099999us);
    TEST_ASSERT_EQUAL(2, *rotary.position());
    rotary.update(code(5), 1100ms);
    TEST_ASSERT_EQUAL(4, *rotary.position());
}

void test_custom_timing() {
    Bench bench({.stable = 5ms, .jumpStable = 50ms});
    bench.settleAt(1);
    bench.hold(2, 8ms);
    TEST_ASSERT_EQUAL(2, bench.current());
    bench.hold(9, 40ms);
    TEST_ASSERT_EQUAL(2, bench.current());
    bench.hold(9, 15ms);
    TEST_ASSERT_EQUAL(9, bench.current());
}

void test_works_after_hours_of_uptime() {
    Rotary12 rotary;
    const Micros later = 100h;  // far past the 71-minute wrap of a 32-bit microsecond counter
    rotary.update(code(2), later);
    rotary.update(code(2), later + 20ms);
    rotary.update(code(3), later + 30ms);
    rotary.update(code(3), later + 49ms);
    TEST_ASSERT_EQUAL(1, *rotary.position());
    rotary.update(code(3), later + 50ms);
    TEST_ASSERT_EQUAL(2, *rotary.position());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_table_matches_plan);
    RUN_TEST(test_only_twelve_of_all_codes_are_valid);
    RUN_TEST(test_phase_mixes_give_only_the_two_known_artefacts);
    RUN_TEST(test_unknown_before_first_update);
    RUN_TEST(test_first_reading_after_boot_uses_short_stable_time);
    RUN_TEST(test_garbage_at_boot_stays_unknown);
    RUN_TEST(test_adjacent_move_after_stable_time);
    RUN_TEST(test_adjacent_across_12_and_1_both_ways);
    RUN_TEST(test_chatter_between_adjacent_positions_gives_one_change);
    RUN_TEST(test_slow_turn_with_long_chatter_never_goes_back);
    RUN_TEST(test_garbage_never_becomes_a_position_and_keeps_the_last_one);
    RUN_TEST(test_garbage_restarts_the_stable_time);
    RUN_TEST(test_each_run_of_an_invalid_code_counts_once);
    RUN_TEST(test_position_6_contact_state_between_12_and_1_is_not_accepted);
    RUN_TEST(test_phase_mix_between_6_and_7_is_not_accepted);
    RUN_TEST(test_phase_mix_between_12_and_1_is_not_accepted);
    RUN_TEST(test_real_two_step_skip_is_accepted_after_the_jump_time);
    RUN_TEST(test_custom_timing);
    RUN_TEST(test_works_after_hours_of_uptime);
    return UNITY_END();
}
