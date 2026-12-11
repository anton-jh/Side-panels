#include <unity.h>

#include <array>
#include <cstddef>
#include <initializer_list>

#include "one_to_one_map.h"

namespace {

using namespace terminals;

constexpr EncoderDef kEncoders[] = {{T(M1, 1), T(M1, 2)}};
constexpr RotaryDef kRotaries[] = {{{T(M2, 1), T(M2, 2), T(M2, 3), T(M2, 4), T(M2, 5), T(M2, 6)}}};
constexpr ScannerWiring kWiring{
    .numModules = 12,
    .encoders = kEncoders,
    .rotaries = kRotaries,
    .analog = {AnalogUse::Used},
};
constexpr OneToOneMap kMap{kWiring};

InputState readyState() {
    InputState s;
    s.ready = true;
    s.numModules = 12;
    s.numEncoders = 1;
    return s;
}

void setPin(InputState& s, Terminal terminal) {
    s.board[terminal.byteIndex()] = static_cast<uint8_t>(s.board[terminal.byteIndex()] | (1u << terminal.bitInByte()));
}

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
    InputState s = readyState();
    setPin(s, T(M3, 1));
    s.analogMv[0] = 3000;
    s.rotaryPos[0] = 4;
    s.encoderCount[0] = 7;
    s.ready = false;
    TEST_ASSERT_TRUE(kMap.map(s) == Outputs{});
    TEST_ASSERT_TRUE(kMap.map(InputState{}) == Outputs{});
}

void test_nothing_active_gives_no_buttons() {
    const Outputs out = kMap.map(readyState());
    assertPressed(out.joystick(Joystick::A), {});
    assertPressed(out.joystick(Joystick::B), {});
    TEST_ASSERT_TRUE(out.keyboard() == KeyboardOutputs{});
    TEST_ASSERT_TRUE(out.joystick(Joystick::A).hat() == HatDirection::Centred);
    TEST_ASSERT_TRUE(out.joystick(Joystick::B).hat() == HatDirection::Centred);
}

void test_terminals_map_to_buttons_in_pin_order() {
    InputState s = readyState();
    setPin(s, T(M3, 1));
    setPin(s, T(M3, 8));
    setPin(s, T(M12, 8));
    assertPressed(kMap.map(s).joystick(Joystick::A), {17, 24, 96});

    InputState first = readyState();
    setPin(first, T(M1, 3));
    assertPressed(kMap.map(first).joystick(Joystick::A), {3});
}

void test_encoder_and_rotary_pins_stay_off() {
    InputState s = readyState();
    s.board[0] = 0xFF;  // M1: encoder on pins 1-2
    s.board[1] = 0xFF;  // M2: rotary on pins 1-6
    assertPressed(kMap.map(s).joystick(Joystick::A), {3, 4, 5, 6, 7, 8, 15, 16});
}

void test_only_modules_in_the_state_count() {
    InputState s = readyState();
    s.numModules = 2;
    setPin(s, T(M3, 1));
    assertPressed(kMap.map(s).joystick(Joystick::A), {});
}

void test_analog_scales_to_the_axis_range() {
    InputState s = readyState();
    s.analogMv = {0, 1550, 3100, 4000, 1, 3099, 0, 0};
    const JoystickOutputs ja = kMap.map(s).joystick(Joystick::A);
    TEST_ASSERT_EQUAL(0, ja.axis(JoyAxis::X));
    TEST_ASSERT_EQUAL(kAxisCentre, ja.axis(JoyAxis::Y));
    TEST_ASSERT_EQUAL(kAxisMax, ja.axis(JoyAxis::Z));
    TEST_ASSERT_EQUAL(kAxisMax, ja.axis(JoyAxis::Rx));  // clamped
    TEST_ASSERT_EQUAL(11, ja.axis(JoyAxis::Ry));
    TEST_ASSERT_EQUAL(32756, ja.axis(JoyAxis::Rz));
    TEST_ASSERT_EQUAL(0, ja.axis(JoyAxis::Slider));
    TEST_ASSERT_EQUAL(0, ja.axis(JoyAxis::Dial));
}

void test_rotary_positions_map_to_jb_buttons() {
    InputState s = readyState();
    s.rotaryPos = {0, 11, kRotaryUnknown, 5};
    assertPressed(kMap.map(s).joystick(Joystick::B), {1, 24, 42});

    s.rotaryPos = {kRotaryUnknown, kRotaryUnknown, 11, kRotaryUnknown};
    assertPressed(kMap.map(s).joystick(Joystick::B), {36});

    s.rotaryPos[2] = 12;  // out of range: not a position
    assertPressed(kMap.map(s).joystick(Joystick::B), {});
}

uint16_t encoderAxis(int16_t count, std::size_t encoder = 0) {
    InputState s = readyState();
    s.numEncoders = 8;
    s.encoderCount[encoder] = count;
    return kMap.map(s).joystick(Joystick::B).axis(static_cast<JoyAxis>(encoder));
}

void test_encoder_counts_step_the_jb_axes() {
    TEST_ASSERT_EQUAL(kAxisCentre, encoderAxis(0));
    TEST_ASSERT_EQUAL(kAxisCentre + 1024, encoderAxis(1));
    TEST_ASSERT_EQUAL(kAxisCentre - 1024, encoderAxis(-1));
    TEST_ASSERT_EQUAL(0, encoderAxis(-16));
    TEST_ASSERT_EQUAL(0, encoderAxis(16));  // wraps: 32 clicks per full range
    TEST_ASSERT_EQUAL(kAxisMax - 1023, encoderAxis(15));
    TEST_ASSERT_EQUAL(kAxisCentre + 1024, encoderAxis(1, 7));
}

void test_encoder_axis_keeps_stepping_across_the_counter_wrap() {
    const uint16_t before = encoderAxis(32767);
    const uint16_t after = encoderAxis(-32768);
    TEST_ASSERT_EQUAL((before + 1024) & kAxisMax, after);
}

void test_encoders_beyond_the_state_count_stay_centred() {
    InputState s = readyState();
    s.numEncoders = 1;
    s.encoderCount[1] = 5;
    const JoystickOutputs jb = kMap.map(s).joystick(Joystick::B);
    TEST_ASSERT_EQUAL(kAxisCentre, jb.axis(JoyAxis::Y));
}

void test_same_state_gives_same_outputs() {
    InputState s = readyState();
    setPin(s, T(M5, 2));
    s.analogMv[3] = 1234;
    s.rotaryPos[0] = 7;
    s.encoderCount[0] = -3;
    TEST_ASSERT_TRUE(kMap.map(s) == kMap.map(s));
}

void test_encoder_limit() {
    static_assert(fitsOneToOne(kWiring));
    constexpr std::array<EncoderDef, 9> nine = {{
        {T(M1, 1), T(M1, 2)},
        {T(M1, 3), T(M1, 4)},
        {T(M1, 5), T(M1, 6)},
        {T(M1, 7), T(M1, 8)},
        {T(M2, 1), T(M2, 2)},
        {T(M2, 3), T(M2, 4)},
        {T(M2, 5), T(M2, 6)},
        {T(M2, 7), T(M2, 8)},
        {T(M3, 1), T(M3, 2)},
    }};
    static_assert(fitsOneToOne({.numModules = 3, .encoders = std::span(nine).first(8)}));
    static_assert(!fitsOneToOne({.numModules = 3, .encoders = nine}));
    TEST_ASSERT_FALSE(fitsOneToOne({.numModules = 3, .encoders = nine}));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_not_ready_is_neutral);
    RUN_TEST(test_nothing_active_gives_no_buttons);
    RUN_TEST(test_terminals_map_to_buttons_in_pin_order);
    RUN_TEST(test_encoder_and_rotary_pins_stay_off);
    RUN_TEST(test_only_modules_in_the_state_count);
    RUN_TEST(test_analog_scales_to_the_axis_range);
    RUN_TEST(test_rotary_positions_map_to_jb_buttons);
    RUN_TEST(test_encoder_counts_step_the_jb_axes);
    RUN_TEST(test_encoder_axis_keeps_stepping_across_the_counter_wrap);
    RUN_TEST(test_encoders_beyond_the_state_count_stay_centred);
    RUN_TEST(test_same_state_gives_same_outputs);
    RUN_TEST(test_encoder_limit);
    return UNITY_END();
}
