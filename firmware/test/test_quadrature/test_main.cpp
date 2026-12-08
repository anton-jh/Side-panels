#include <unity.h>

#include <cstdint>

#include "quadrature.h"

namespace {

// Contact levels (A, B) by state, clockwise: open-open (detent), closed-open, closed-closed,
// open-closed.
constexpr bool kA[4] = {false, true, true, false};
constexpr bool kB[4] = {false, false, true, true};

// A simulated knob that drives a decoder through the quadrature states.
struct Knob {
    explicit Knob(QuadratureConfig config = {}, int startState = 0) : decoder(config), state(startState) {
        send(state);
    }

    void send(int s) {
        const int i = ((s % 4) + 4) % 4;
        decoder.update(kA[i], kB[i]);
    }

    // Moves `steps` quadrature states (negative = counter-clockwise), with a few samples per state.
    // With bounce, the contact that changes chatters before settling.
    void turn(int steps, bool bounce = false) {
        const int direction = steps > 0 ? 1 : -1;
        for (int i = 0; i != steps; i += direction) {
            const int from = state;
            state += direction;
            if (bounce) {
                send(state);
                send(from);
                send(state);
                send(from);
            }
            for (int s = 0; s < 5; ++s) {
                send(state);
            }
        }
    }

    int16_t count() const { return decoder.count(); }

    QuadratureDecoder decoder;
    int state;
};

void test_first_sample_counts_nothing() {
    Knob knob;
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
    knob.send(0);
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
}

void test_clockwise_four_steps_per_detent() {
    Knob knob;
    knob.turn(3);
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
    knob.turn(1);
    TEST_ASSERT_EQUAL_INT16(1, knob.count());
    knob.turn(40);
    TEST_ASSERT_EQUAL_INT16(11, knob.count());
}

void test_counter_clockwise_four_steps_per_detent() {
    Knob knob;
    knob.turn(-4);
    TEST_ASSERT_EQUAL_INT16(-1, knob.count());
    knob.turn(-8);
    TEST_ASSERT_EQUAL_INT16(-3, knob.count());
}

void test_two_steps_per_detent() {
    Knob knob({.stepsPerDetent = StepsPerDetent{2}});
    knob.turn(1);
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
    knob.turn(1);
    TEST_ASSERT_EQUAL_INT16(1, knob.count());
    knob.turn(4);
    TEST_ASSERT_EQUAL_INT16(3, knob.count());
    knob.turn(-6);
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
}

void test_one_step_per_detent() {
    Knob knob({.stepsPerDetent = StepsPerDetent{1}});
    knob.turn(1);
    TEST_ASSERT_EQUAL_INT16(1, knob.count());
    knob.turn(5);
    TEST_ASSERT_EQUAL_INT16(6, knob.count());
    knob.turn(-7);
    TEST_ASSERT_EQUAL_INT16(-1, knob.count());
}

void test_invert() {
    Knob knob({.invert = true});
    knob.turn(8);
    TEST_ASSERT_EQUAL_INT16(-2, knob.count());
    knob.turn(-4);
    TEST_ASSERT_EQUAL_INT16(-1, knob.count());
}

void test_bounce_at_every_edge_gives_one_count_per_click() {
    Knob knob;
    knob.turn(40, true);
    TEST_ASSERT_EQUAL_INT16(10, knob.count());
    knob.turn(-20, true);
    TEST_ASSERT_EQUAL_INT16(5, knob.count());
}

void test_bounce_with_two_steps_per_detent() {
    Knob knob({.stepsPerDetent = StepsPerDetent{2}});
    knob.turn(20, true);
    TEST_ASSERT_EQUAL_INT16(10, knob.count());
}

void test_wiggle_at_detent_counts_nothing() {
    Knob knob;
    for (int i = 0; i < 50; ++i) {
        knob.turn(1);
        knob.turn(-1);
        knob.turn(-1);
        knob.turn(1);
    }
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
}

void test_part_of_a_click_and_back_counts_nothing() {
    Knob knob;
    knob.turn(3);
    knob.turn(-3);
    knob.turn(-2);
    knob.turn(2);
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
}

void test_reversal_halfway_through_a_click() {
    Knob knob;
    knob.turn(4);
    knob.turn(2);
    knob.turn(-2);
    TEST_ASSERT_EQUAL_INT16(1, knob.count());
    knob.turn(-4);
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
}

void test_skipped_state_is_counted_and_the_next_click_counts() {
    Knob knob;
    knob.send(2);  // state 0 -> 2: both contacts changed between two samples
    TEST_ASSERT_EQUAL_UINT32(1, knob.decoder.skippedStates());
    knob.state = 2;
    knob.turn(2);  // on to the detent: that click can't be told apart from noise
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
    knob.turn(4);  // the next click counts normally
    TEST_ASSERT_EQUAL_INT16(1, knob.count());
    TEST_ASSERT_EQUAL_UINT32(1, knob.decoder.skippedStates());
}

void test_skip_landing_on_the_detent_counts_nothing() {
    Knob cw;
    cw.turn(2);
    cw.send(0);  // 2 -> 0 while turning clockwise
    TEST_ASSERT_EQUAL_INT16(0, cw.count());

    Knob ccw;
    ccw.turn(-2);
    ccw.send(0);  // 2 -> 0 while turning counter-clockwise
    TEST_ASSERT_EQUAL_INT16(0, ccw.count());
    TEST_ASSERT_EQUAL_UINT32(1, ccw.decoder.skippedStates());
    ccw.state = 0;
    ccw.turn(-4);
    TEST_ASSERT_EQUAL_INT16(-1, ccw.count());
}

void test_skip_while_turning_counter_clockwise() {
    Knob knob;
    knob.turn(-1);
    knob.send(1);  // 3 -> 1
    knob.state = 1;
    knob.turn(-1);  // on to the detent
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
    knob.turn(-8);
    TEST_ASSERT_EQUAL_INT16(-2, knob.count());
}

// A wiring fault or noise that keeps skipping states and never reaches a detent: clockwise steps
// pile up between the skips. They must never come out as clicks, in either direction.
void test_endless_skips_without_a_detent_never_count() {
    Knob knob;
    knob.send(1);
    for (int i = 0; i < 1000; ++i) {
        knob.send(2);
        knob.send(3);
        knob.send(1);  // 3 -> 1 skips state 0
    }
    TEST_ASSERT_EQUAL_UINT32(1000, knob.decoder.skippedStates());
    knob.send(0);  // finally back at the detent
    TEST_ASSERT_EQUAL_INT16(0, knob.count());
    knob.state = 0;
    knob.turn(4);
    TEST_ASSERT_EQUAL_INT16(1, knob.count());
}

void test_boot_halfway_through_a_click() {
    Knob cw({}, 2);
    cw.turn(2);
    TEST_ASSERT_EQUAL_INT16(0, cw.count());
    cw.turn(4);
    TEST_ASSERT_EQUAL_INT16(1, cw.count());

    Knob ccw({}, 2);
    ccw.turn(-2);
    TEST_ASSERT_EQUAL_INT16(0, ccw.count());
    ccw.turn(-4);
    TEST_ASSERT_EQUAL_INT16(-1, ccw.count());
}

void test_counter_wraps_and_differences_stay_right() {
    Knob knob({.stepsPerDetent = StepsPerDetent{1}});
    knob.turn(32767);
    TEST_ASSERT_EQUAL_INT16(32767, knob.count());
    const int16_t last = knob.count();
    knob.turn(3);
    TEST_ASSERT_EQUAL_INT16(-32766, knob.count());
    TEST_ASSERT_EQUAL_INT16(3, static_cast<int16_t>(knob.count() - last));

    const int16_t before = knob.count();
    knob.turn(-5);
    TEST_ASSERT_EQUAL_INT16(32765, knob.count());
    TEST_ASSERT_EQUAL_INT16(-5, static_cast<int16_t>(knob.count() - before));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_sample_counts_nothing);
    RUN_TEST(test_clockwise_four_steps_per_detent);
    RUN_TEST(test_counter_clockwise_four_steps_per_detent);
    RUN_TEST(test_two_steps_per_detent);
    RUN_TEST(test_one_step_per_detent);
    RUN_TEST(test_invert);
    RUN_TEST(test_bounce_at_every_edge_gives_one_count_per_click);
    RUN_TEST(test_bounce_with_two_steps_per_detent);
    RUN_TEST(test_wiggle_at_detent_counts_nothing);
    RUN_TEST(test_part_of_a_click_and_back_counts_nothing);
    RUN_TEST(test_reversal_halfway_through_a_click);
    RUN_TEST(test_skipped_state_is_counted_and_the_next_click_counts);
    RUN_TEST(test_skip_landing_on_the_detent_counts_nothing);
    RUN_TEST(test_skip_while_turning_counter_clockwise);
    RUN_TEST(test_endless_skips_without_a_detent_never_count);
    RUN_TEST(test_boot_halfway_through_a_click);
    RUN_TEST(test_counter_wraps_and_differences_stay_right);
    return UNITY_END();
}
