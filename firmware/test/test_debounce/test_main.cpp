#include <unity.h>

#include <array>
#include <cstdint>

#include "debounce.h"

using namespace std::chrono_literals;

namespace {

constexpr Micros kTick = 100us;  // 10 kHz scan

// Feeds one byte to a single-byte bank and returns the stable byte.
uint8_t feed(DebounceBank<1>& bank, uint8_t raw, Micros now) {
    bank.update(std::array<uint8_t, 1>{raw}, now);
    return bank.stable()[0];
}

// Feeds `raw` every tick from `from` (inclusive) to `to` (exclusive).
void hold(DebounceBank<1>& bank, uint8_t raw, Micros from, Micros to) {
    for (Micros t = from; t < to; t += kTick) {
        feed(bank, raw, t);
    }
}

void test_first_update_is_taken_as_stable() {
    DebounceBank<1> bank;
    TEST_ASSERT_EQUAL_HEX8(0xA5, feed(bank, 0xA5, 0us));
}

void test_first_update_with_nothing_active() {
    DebounceBank<1> bank;
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x00, 0us));
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x00, 100us));
}

void test_change_accepted_exactly_at_confirm_time() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x01, 1000us));
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x01, 1100us));
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x01, 1299us));
    TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, 0x01, 1300us));
}

void test_single_sample_glitch_is_rejected() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    feed(bank, 0x01, 100us);
    feed(bank, 0x00, 200us);
    hold(bank, 0x00, 300us, 20ms);
    TEST_ASSERT_EQUAL_HEX8(0x00, bank.stable()[0]);
}

void test_glitch_restarts_confirm_time() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    feed(bank, 0x01, 100us);
    feed(bank, 0x01, 200us);
    feed(bank, 0x00, 300us);  // back for one sample
    feed(bank, 0x01, 400us);
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x01, 600us));
    TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, 0x01, 700us));
}

void test_bounce_during_lockout_is_ignored() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    hold(bank, 0x01, 1000us, 1400us);  // accepted at 1300 us, locked until 9300 us
    TEST_ASSERT_EQUAL_HEX8(0x01, bank.stable()[0]);
    for (Micros t = 1400us; t < 9300us; t += kTick) {
        const uint8_t bouncing = ((t / kTick) % 3 == 0) ? 0x00 : 0x01;
        TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, bouncing, t));
    }
}

void test_change_held_through_lockout_is_accepted_when_it_ends() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    hold(bank, 0x01, 1000us, 1400us);  // accepted at 1300 us, locked until 9300 us
    hold(bank, 0x00, 1400us, 9300us);  // a very short press: released at once, held released
    TEST_ASSERT_EQUAL_HEX8(0x01, bank.stable()[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x00, 9300us));
}

void test_bounce_right_after_lockout_needs_confirm_again() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    hold(bank, 0x01, 1000us, 1400us);  // accepted at 1300 us, locked until 9300 us
    hold(bank, 0x01, 1400us, 9300us);
    TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, 0x00, 9300us));  // glitch starts at lockout end
    TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, 0x01, 9400us));
    hold(bank, 0x01, 9500us, 30ms);
    TEST_ASSERT_EQUAL_HEX8(0x01, bank.stable()[0]);
}

void test_custom_timing() {
    DebounceBank<1> bank({.confirm = 1ms, .lockout = 20ms});
    feed(bank, 0x00, 0us);
    hold(bank, 0x01, 1000us, 2000us);
    TEST_ASSERT_EQUAL_HEX8(0x00, bank.stable()[0]);
    TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, 0x01, 2000us));
    hold(bank, 0x00, 2100us, 22000us);  // still locked
    TEST_ASSERT_EQUAL_HEX8(0x01, bank.stable()[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x00, 22000us));
}

// Simulated press with bounce, sampled at a given rate. Returns how many times the stable bit
// changed and when the press was accepted.
struct PressResult {
    int changes = 0;
    Micros pressedAt{};
    Micros releasedAt{};
};

PressResult runBouncyPress(Micros tick) {
    DebounceBank<1> bank;
    // Contact closes at 1 ms, bounces for 2 ms, stays closed until 30 ms, bounces open for 2 ms.
    // Each bounce lasts 250 us, shorter than the 300 us confirm time.
    auto contact = [](Micros t) -> uint8_t {
        if (t < 1ms || t >= 32ms) return 0;
        if (t < 3ms) return ((t / 250us) % 2 == 0) ? 1 : 0;
        if (t < 30ms) return 1;
        return ((t / 250us) % 2 == 0) ? 0 : 1;
    };
    PressResult result;
    uint8_t last = feed(bank, 0, 0us);
    for (Micros t = tick; t < 60ms; t += tick) {
        const uint8_t now = feed(bank, contact(t), t);
        if (now != last) {
            (result.changes == 0 ? result.pressedAt : result.releasedAt) = t;
            ++result.changes;
            last = now;
        }
    }
    TEST_ASSERT_EQUAL_HEX8(0x00, last);
    return result;
}

void test_same_result_at_10khz_and_5khz() {
    const PressResult fast = runBouncyPress(100us);
    const PressResult slow = runBouncyPress(200us);
    TEST_ASSERT_EQUAL(2, fast.changes);  // one press, one release
    TEST_ASSERT_EQUAL(2, slow.changes);
    // Each change is accepted once its bounce has ended plus confirm, give or take one sample.
    TEST_ASSERT_INT64_WITHIN(200, 3300, fast.pressedAt.count());
    TEST_ASSERT_INT64_WITHIN(200, 3300, slow.pressedAt.count());
    TEST_ASSERT_INT64_WITHIN(200, 32300, fast.releasedAt.count());
    TEST_ASSERT_INT64_WITHIN(200, 32300, slow.releasedAt.count());
}

void test_bits_are_independent() {
    DebounceBank<2> bank;
    bank.update(std::array<uint8_t, 2>{0x00, 0xFF}, 0us);
    // Byte 0 bit 3 goes active and stays; byte 1 bit 7 only glitches.
    bank.update(std::array<uint8_t, 2>{0x08, 0x7F}, 100us);
    bank.update(std::array<uint8_t, 2>{0x08, 0xFF}, 200us);
    bank.update(std::array<uint8_t, 2>{0x08, 0xFF}, 300us);
    bank.update(std::array<uint8_t, 2>{0x08, 0xFF}, 400us);
    TEST_ASSERT_EQUAL_HEX8(0x08, bank.stable()[0]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, bank.stable()[1]);
    // While byte 0 bit 3 is locked, byte 0 bit 0 can still change.
    bank.update(std::array<uint8_t, 2>{0x09, 0xFF}, 500us);
    bank.update(std::array<uint8_t, 2>{0x09, 0xFF}, 800us);
    TEST_ASSERT_EQUAL_HEX8(0x09, bank.stable()[0]);
}

void test_all_bits_of_a_byte_at_once() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    hold(bank, 0xFF, 100us, 400us);
    TEST_ASSERT_EQUAL_HEX8(0xFF, feed(bank, 0xFF, 400us));
}

void test_works_after_hours_of_uptime() {
    DebounceBank<1> bank;
    feed(bank, 0x00, 0us);
    const Micros later = 100h;  // far past the 71-minute wrap of a 32-bit microsecond counter
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x01, later));
    TEST_ASSERT_EQUAL_HEX8(0x00, feed(bank, 0x01, later + 200us));
    TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, 0x01, later + 300us));
    TEST_ASSERT_EQUAL_HEX8(0x01, feed(bank, 0x00, later + 400us));  // locked
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_update_is_taken_as_stable);
    RUN_TEST(test_first_update_with_nothing_active);
    RUN_TEST(test_change_accepted_exactly_at_confirm_time);
    RUN_TEST(test_single_sample_glitch_is_rejected);
    RUN_TEST(test_glitch_restarts_confirm_time);
    RUN_TEST(test_bounce_during_lockout_is_ignored);
    RUN_TEST(test_change_held_through_lockout_is_accepted_when_it_ends);
    RUN_TEST(test_bounce_right_after_lockout_needs_confirm_again);
    RUN_TEST(test_custom_timing);
    RUN_TEST(test_same_result_at_10khz_and_5khz);
    RUN_TEST(test_bits_are_independent);
    RUN_TEST(test_all_bits_of_a_byte_at_once);
    RUN_TEST(test_works_after_hours_of_uptime);
    return UNITY_END();
}
