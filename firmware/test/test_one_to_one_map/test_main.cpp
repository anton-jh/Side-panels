#include <unity.h>

#include <array>
#include <cstddef>
#include <initializer_list>

#include "one_to_one_map.h"

namespace {

using namespace terminals;

// Unit A: 12 modules, one encoder on M1 pins 1-2, one rotary on M2 pins 1-6.
constexpr EncoderDef kEncodersA[] = {{T(M1, 1), T(M1, 2)}};
constexpr RotaryDef kRotariesA[] = {{{T(M2, 1), T(M2, 2), T(M2, 3), T(M2, 4), T(M2, 5), T(M2, 6)}}};
constexpr ScannerWiring kWiringA{
    .numModules = 12,
    .encoders = kEncodersA,
    .rotaries = kRotariesA,
    .analog = {AnalogUse::Used},
};

// Unit B: 6 modules, two encoders on M6, two rotaries on M4 and M5.
constexpr EncoderDef kEncodersB[] = {{T(M6, 1), T(M6, 2)}, {T(M6, 3), T(M6, 4)}};
constexpr RotaryDef kRotariesB[] = {
    {{T(M4, 1), T(M4, 2), T(M4, 3), T(M4, 4), T(M4, 5), T(M4, 6)}},
    {{T(M5, 1), T(M5, 2), T(M5, 3), T(M5, 4), T(M5, 5), T(M5, 6)}},
};
constexpr ScannerWiring kWiringB{
    .numModules = 6,
    .encoders = kEncodersB,
    .rotaries = kRotariesB,
    .analog = {AnalogUse::Used, AnalogUse::Used},
};

static_assert(fitsOneToOne(kWiringA));  // 96 + 12 + 4 = 112
static_assert(fitsOneToOne(kWiringB));  // 48 + 24 + 8 = 80
constexpr OneToOneMap kMap{kWiringA, kWiringB};

// 11 modules + 3 rotaries + 1 encoder = 88 + 36 + 4 = 128 buttons: exactly full.
constexpr RotaryDef kThreeRotaries[] = {
    {{T(M1, 1), T(M1, 2), T(M1, 3), T(M1, 4), T(M1, 5), T(M1, 6)}},
    {{T(M2, 1), T(M2, 2), T(M2, 3), T(M2, 4), T(M2, 5), T(M2, 6)}},
    {{T(M3, 1), T(M3, 2), T(M3, 3), T(M3, 4), T(M3, 5), T(M3, 6)}},
};
constexpr EncoderDef kTwoEncoders[] = {{T(M4, 1), T(M4, 2)}, {T(M4, 3), T(M4, 4)}};
constexpr ScannerWiring kFull{
    .numModules = 11, .encoders = std::span(kTwoEncoders).first(1), .rotaries = kThreeRotaries};
constexpr ScannerWiring kOneEncoderTooMany{.numModules = 11, .encoders = kTwoEncoders, .rotaries = kThreeRotaries};
constexpr ScannerWiring kOneModuleTooMany{
    .numModules = 12, .encoders = std::span(kTwoEncoders).first(1), .rotaries = kThreeRotaries};

InputState readyState(uint8_t numModules, uint8_t numEncoders) {
    InputState s;
    s.ready = true;
    s.numModules = numModules;
    s.numEncoders = numEncoders;
    return s;
}

// No encoders in the state: an encoder always presses one of its buttons, which would clutter the
// other tests.
InputState readyA() { return readyState(12, 0); }
InputState readyB() { return readyState(6, 0); }
InputState readyWithEncodersA() { return readyState(12, 1); }
InputState readyWithEncodersB() { return readyState(6, 2); }

void setPin(InputState& s, Terminal terminal) {
    s.board[terminal.byteIndex()] = static_cast<uint8_t>(s.board[terminal.byteIndex()] | (1u << terminal.bitInByte()));
}

const JoystickOutputs& ja(const Outputs& out) { return out.joystick(Joystick::A); }
const JoystickOutputs& jb(const Outputs& out) { return out.joystick(Joystick::B); }

Outputs mapA(const InputState& unitA) { return kMap.map(unitA, InputState{}); }
Outputs mapB(const InputState& unitB) { return kMap.map(InputState{}, unitB); }

// The numbers of the pressed buttons, in order.
std::array<int, JoyButton::kCount + 1> pressed(const JoystickOutputs& joystick) {
    std::array<int, JoyButton::kCount + 1> numbers{};
    std::size_t count = 0;
    for (int n = 1; n <= JoyButton::kCount; ++n) {
        if (joystick.button(*JoyButton::fromNumber(n))) {
            numbers[count++] = n;
        }
    }
    return numbers;
}

void assertPressed(const JoystickOutputs& joystick, std::initializer_list<int> expected) {
    const auto actual = pressed(joystick);
    std::size_t i = 0;
    for (const int n : expected) {
        TEST_ASSERT_EQUAL(n, actual[i++]);
    }
    TEST_ASSERT_EQUAL(0, actual[i]);
}

void test_not_ready_is_neutral() {
    InputState s = readyA();
    setPin(s, T(M3, 1));
    s.analogMv[0] = 3000;
    s.rotaryPos[0] = 4;
    s.encoderCount[0] = 7;
    s.ready = false;
    TEST_ASSERT_TRUE(kMap.map(s, s) == Outputs{});
    TEST_ASSERT_TRUE(kMap.map(InputState{}, InputState{}) == Outputs{});
}

void test_unit_b_absent_leaves_jb_neutral_and_ja_working() {
    InputState a = readyA();
    setPin(a, T(M3, 1));
    const Outputs out = kMap.map(a, InputState{});
    assertPressed(ja(out), {17});
    TEST_ASSERT_TRUE(jb(out) == JoystickOutputs{});
}

void test_unit_a_neutral_leaves_jb_working() {
    InputState b = readyB();
    setPin(b, T(M1, 1));
    const Outputs out = kMap.map(InputState{}, b);
    TEST_ASSERT_TRUE(ja(out) == JoystickOutputs{});
    assertPressed(jb(out), {1});
}

void test_nothing_active_presses_only_each_encoders_first_button() {
    const Outputs out = kMap.map(readyWithEncodersA(), readyWithEncodersB());
    assertPressed(ja(out), {109});
    assertPressed(jb(out), {73, 77});
    TEST_ASSERT_TRUE(out.keyboard() == KeyboardOutputs{});
    TEST_ASSERT_TRUE(ja(out).hat() == HatDirection::Centred);
    TEST_ASSERT_TRUE(jb(out).hat() == HatDirection::Centred);
}

void test_terminals_map_to_buttons_in_pin_order() {
    InputState a = readyA();
    setPin(a, T(M3, 1));
    setPin(a, T(M3, 8));
    setPin(a, T(M12, 8));
    assertPressed(ja(mapA(a)), {17, 24, 96});

    InputState b = readyB();
    setPin(b, T(M1, 3));
    setPin(b, T(M3, 8));
    assertPressed(jb(mapB(b)), {3, 24});
}

void test_encoder_and_rotary_pins_stay_off() {
    InputState a = readyA();
    a.board[0] = 0xFF;  // M1: encoder on pins 1-2
    a.board[1] = 0xFF;  // M2: rotary on pins 1-6
    assertPressed(ja(mapA(a)), {3, 4, 5, 6, 7, 8, 15, 16});

    InputState b = readyB();
    b.board[3] = 0xFF;  // M4: rotary on pins 1-6
    b.board[5] = 0xFF;  // M6: encoders on pins 1-4
    assertPressed(jb(mapB(b)), {31, 32, 45, 46, 47, 48});
}

void test_only_modules_in_the_state_count() {
    InputState a = readyA();
    a.numModules = 2;
    setPin(a, T(M3, 1));
    assertPressed(ja(mapA(a)), {});
}

void test_modules_beyond_the_wiring_table_are_ignored() {
    InputState b = readyB();
    b.numModules = 8;  // unit B flashed with other wiring: no overlap with the rotary buttons
    setPin(b, T(M7, 1));
    setPin(b, T(M8, 8));
    assertPressed(jb(mapB(b)), {});
}

void test_analog_scales_to_the_axis_range() {
    InputState a = readyA();
    a.analogMv = {0, 1550, 3100, 4000, 1, 3099, 0, 0};
    const JoystickOutputs joystick = ja(mapA(a));
    TEST_ASSERT_EQUAL(0, joystick.axis(JoyAxis::X));
    TEST_ASSERT_EQUAL(kAxisCentre, joystick.axis(JoyAxis::Y));
    TEST_ASSERT_EQUAL(kAxisMax, joystick.axis(JoyAxis::Z));
    TEST_ASSERT_EQUAL(kAxisMax, joystick.axis(JoyAxis::Rx));  // clamped
    TEST_ASSERT_EQUAL(11, joystick.axis(JoyAxis::Ry));
    TEST_ASSERT_EQUAL(32756, joystick.axis(JoyAxis::Rz));
    TEST_ASSERT_EQUAL(0, joystick.axis(JoyAxis::Slider));
    TEST_ASSERT_EQUAL(0, joystick.axis(JoyAxis::Dial));

    InputState b = readyB();
    b.analogMv[1] = 1550;
    TEST_ASSERT_EQUAL(kAxisCentre, jb(mapB(b)).axis(JoyAxis::Y));
}

void test_rotary_positions_follow_the_terminals() {
    InputState a = readyA();
    a.rotaryPos[0] = 0;
    assertPressed(ja(mapA(a)), {97});  // 12 modules: buttons 1-96, then rotary 0
    a.rotaryPos[0] = 11;
    assertPressed(ja(mapA(a)), {108});

    InputState b = readyB();
    b.rotaryPos = {0, 11, kRotaryUnknown, kRotaryUnknown};
    assertPressed(jb(mapB(b)), {49, 72});  // 6 modules: rotary 0 = 49-60, rotary 1 = 61-72
}

void test_unknown_and_invalid_rotary_positions_press_nothing() {
    InputState b = readyB();
    b.rotaryPos = {kRotaryUnknown, 12, kRotaryUnknown, kRotaryUnknown};
    assertPressed(jb(mapB(b)), {});
}

void test_rotaries_beyond_the_wiring_table_are_ignored() {
    InputState a = readyA();
    a.rotaryPos = {kRotaryUnknown, 3, 4, 5};  // unit A's table has one rotary
    assertPressed(ja(mapA(a)), {});
}

void test_encoder_steps_through_its_four_buttons() {
    // Unit B: 48 terminal buttons + 2 rotaries = 72, so encoder 0 is 73-76, encoder 1 is 77-80.
    InputState b = readyWithEncodersB();
    assertPressed(jb(mapB(b)), {73, 77});
    b.encoderCount = {1, 2};
    assertPressed(jb(mapB(b)), {74, 79});
    b.encoderCount = {3, 4};
    assertPressed(jb(mapB(b)), {76, 77});
    b.encoderCount = {-1, -2};
    assertPressed(jb(mapB(b)), {76, 79});
    b.encoderCount = {-4, -5};
    assertPressed(jb(mapB(b)), {73, 80});
}

void test_encoder_keeps_stepping_across_the_counter_wrap() {
    InputState b = readyWithEncodersB();
    b.encoderCount[0] = 32767;
    assertPressed(jb(mapB(b)), {76, 77});
    b.encoderCount[0] = -32768;
    assertPressed(jb(mapB(b)), {73, 77});
}

void test_encoders_beyond_the_state_count_press_nothing() {
    InputState b = readyWithEncodersB();
    b.numEncoders = 1;
    b.encoderCount[1] = 5;
    assertPressed(jb(mapB(b)), {73});
}

void test_unit_a_encoder_follows_its_rotary() {
    InputState a = readyWithEncodersA();
    a.encoderCount[0] = 2;
    assertPressed(ja(mapA(a)), {111});  // 96 + 12 = 108, encoder 0 = 109-112
}

void test_same_state_gives_same_outputs() {
    InputState a = readyA();
    setPin(a, T(M5, 2));
    a.analogMv[3] = 1234;
    a.rotaryPos[0] = 7;
    a.encoderCount[0] = -3;
    TEST_ASSERT_TRUE(kMap.map(a, readyB()) == kMap.map(a, readyB()));
}

void test_button_budget() {
    TEST_ASSERT_EQUAL_size_t(112, oneToOneButtons(kWiringA));
    TEST_ASSERT_EQUAL_size_t(80, oneToOneButtons(kWiringB));
    static_assert(oneToOneButtons(kFull) == 128);
    static_assert(fitsOneToOne(kFull));
    static_assert(!fitsOneToOne(kOneEncoderTooMany));
    static_assert(!fitsOneToOne(kOneModuleTooMany));
    TEST_ASSERT_FALSE(fitsOneToOne(kOneEncoderTooMany));
}

void test_full_layout_reaches_button_128() {
    constexpr OneToOneJoystick joystick{kFull};
    InputState s = readyState(11, 1);
    s.rotaryPos = {0, 5, 11, kRotaryUnknown};
    s.encoderCount[0] = 3;
    setPin(s, T(M11, 8));
    assertPressed(joystick.map(s), {88, 89, 106, 124, 128});
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_not_ready_is_neutral);
    RUN_TEST(test_unit_b_absent_leaves_jb_neutral_and_ja_working);
    RUN_TEST(test_unit_a_neutral_leaves_jb_working);
    RUN_TEST(test_nothing_active_presses_only_each_encoders_first_button);
    RUN_TEST(test_terminals_map_to_buttons_in_pin_order);
    RUN_TEST(test_encoder_and_rotary_pins_stay_off);
    RUN_TEST(test_only_modules_in_the_state_count);
    RUN_TEST(test_modules_beyond_the_wiring_table_are_ignored);
    RUN_TEST(test_analog_scales_to_the_axis_range);
    RUN_TEST(test_rotary_positions_follow_the_terminals);
    RUN_TEST(test_unknown_and_invalid_rotary_positions_press_nothing);
    RUN_TEST(test_rotaries_beyond_the_wiring_table_are_ignored);
    RUN_TEST(test_encoder_steps_through_its_four_buttons);
    RUN_TEST(test_encoder_keeps_stepping_across_the_counter_wrap);
    RUN_TEST(test_encoders_beyond_the_state_count_press_nothing);
    RUN_TEST(test_unit_a_encoder_follows_its_rotary);
    RUN_TEST(test_same_state_gives_same_outputs);
    RUN_TEST(test_button_budget);
    RUN_TEST(test_full_layout_reaches_button_128);
    return UNITY_END();
}
