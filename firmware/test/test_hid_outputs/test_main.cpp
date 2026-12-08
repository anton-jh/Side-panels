#include <unity.h>

#include <cstddef>

#include "hid_names.h"
#include "hid_outputs.h"

namespace {

void test_joystick_starts_neutral() {
    const JoystickOutputs joystick;
    for (int n = 1; n <= JoyButton::kCount; ++n) {
        TEST_ASSERT_FALSE(joystick.button(*JoyButton::fromNumber(n)));
    }
    for (std::size_t i = 0; i < kNumJoyAxes; ++i) {
        TEST_ASSERT_EQUAL_UINT16(kAxisCentre, joystick.axis(static_cast<JoyAxis>(i)));
    }
    TEST_ASSERT_TRUE(joystick.hat() == HatDirection::Centred);
}

void test_buttons_set_and_clear_only_themselves() {
    JoystickOutputs joystick;
    joystick.setButton(JoyButton{1}, true);
    joystick.setButton(JoyButton{9}, true);
    joystick.setButton(JoyButton{128}, true);
    TEST_ASSERT_TRUE(joystick.button(JoyButton{1}));
    TEST_ASSERT_FALSE(joystick.button(JoyButton{2}));
    TEST_ASSERT_TRUE(joystick.button(JoyButton{9}));
    TEST_ASSERT_TRUE(joystick.button(JoyButton{128}));

    joystick.setButton(JoyButton{9}, false);
    TEST_ASSERT_TRUE(joystick.button(JoyButton{1}));
    TEST_ASSERT_FALSE(joystick.button(JoyButton{9}));
    TEST_ASSERT_TRUE(joystick.button(JoyButton{128}));

    joystick.setButton(JoyButton{1}, true);  // setting twice keeps it on
    TEST_ASSERT_TRUE(joystick.button(JoyButton{1}));
}

void test_axis_values_are_clamped_to_the_report_range() {
    JoystickOutputs joystick;
    joystick.setAxis(JoyAxis::X, 0);
    joystick.setAxis(JoyAxis::Dial, kAxisMax);
    joystick.setAxis(JoyAxis::Rz, 40000);
    TEST_ASSERT_EQUAL_UINT16(0, joystick.axis(JoyAxis::X));
    TEST_ASSERT_EQUAL_UINT16(kAxisMax, joystick.axis(JoyAxis::Dial));
    TEST_ASSERT_EQUAL_UINT16(kAxisMax, joystick.axis(JoyAxis::Rz));
    TEST_ASSERT_EQUAL_UINT16(kAxisCentre, joystick.axis(JoyAxis::Y));
}

void test_runtime_button_numbers_are_checked() {
    TEST_ASSERT_FALSE(JoyButton::fromNumber(0).has_value());
    TEST_ASSERT_FALSE(JoyButton::fromNumber(129).has_value());
    TEST_ASSERT_FALSE(JoyButton::fromNumber(-1).has_value());
    TEST_ASSERT_EQUAL_UINT8(1, JoyButton::fromNumber(1)->number());
    TEST_ASSERT_EQUAL_UINT8(128, JoyButton::fromNumber(128)->number());
}

void test_runtime_key_usages_are_checked() {
    TEST_ASSERT_FALSE(Key::fromUsage(0x00).has_value());
    TEST_ASSERT_FALSE(Key::fromUsage(0x03).has_value());  // ErrorUndefined, not a key
    TEST_ASSERT_FALSE(Key::fromUsage(0xE8).has_value());
    TEST_ASSERT_FALSE(Key::fromUsage(0x100).has_value());
    TEST_ASSERT_EQUAL_UINT8(0x04, Key::fromUsage(0x04)->usage());
    TEST_ASSERT_FALSE(Key::fromUsage(0xDF)->isModifier());
    TEST_ASSERT_TRUE(Key::fromUsage(0xE0)->isModifier());
    TEST_ASSERT_TRUE(Key::fromUsage(0xE7)->isModifier());
}

void test_keys_go_down_and_up() {
    KeyboardOutputs keyboard;
    keyboard.set(Key{0x04}, true);
    keyboard.set(Key{0xE1}, true);
    TEST_ASSERT_TRUE(keyboard.isDown(Key{0x04}));
    TEST_ASSERT_FALSE(keyboard.isDown(Key{0x05}));
    TEST_ASSERT_TRUE(keyboard.isDown(Key{0xE1}));
    keyboard.set(Key{0x04}, false);
    TEST_ASSERT_FALSE(keyboard.isDown(Key{0x04}));
    TEST_ASSERT_TRUE(keyboard.isDown(Key{0xE1}));
}

void test_default_build_has_one_joystick_per_unit() {
    TEST_ASSERT_EQUAL_size_t(2, kNumJoysticks);
    TEST_ASSERT_TRUE(kJoysticks[0] == Joystick::A);
    TEST_ASSERT_TRUE(kJoysticks[1] == Joystick::B);
    TEST_ASSERT_FALSE(isEnabled(Joystick::A2));
    TEST_ASSERT_FALSE(isEnabled(Joystick::B2));
}

void test_joysticks_are_independent() {
    Outputs outputs;
    outputs.joystick(Joystick::B).setButton(JoyButton{5}, true);
    outputs.joystick(Joystick::A).setAxis(JoyAxis::Z, 7);
    TEST_ASSERT_FALSE(outputs.joystick(Joystick::A).button(JoyButton{5}));
    TEST_ASSERT_TRUE(outputs.joystick(Joystick::B).button(JoyButton{5}));
    TEST_ASSERT_EQUAL_UINT16(kAxisCentre, outputs.joystick(Joystick::B).axis(JoyAxis::Z));
    TEST_ASSERT_TRUE(outputs != Outputs{});
}

void test_names_round_trip() {
    for (const Joystick joystick : kJoysticks) {
        TEST_ASSERT_TRUE(parseJoystick(joystickName(joystick)) == joystick);
    }
    for (std::size_t i = 0; i < kNumJoyAxes; ++i) {
        const auto axis = static_cast<JoyAxis>(i);
        TEST_ASSERT_TRUE(parseJoyAxis(joyAxisName(axis)) == axis);
    }
    for (int i = 0; i <= static_cast<int>(HatDirection::Centred); ++i) {
        const auto hat = static_cast<HatDirection>(i);
        TEST_ASSERT_TRUE(parseHat(hatName(hat)) == hat);
    }
    TEST_ASSERT_EQUAL_STRING("slider", joyAxisName(JoyAxis::Slider));
    TEST_ASSERT_EQUAL_STRING("up-left", hatName(HatDirection::UpLeft));
}

void test_unknown_names_and_disabled_joysticks_are_refused() {
    TEST_ASSERT_FALSE(parseJoystick("").has_value());
    TEST_ASSERT_FALSE(parseJoystick("JA").has_value());  // case-sensitive, like commands
    TEST_ASSERT_FALSE(parseJoystick("ja2").has_value()); // not enabled in this build
    TEST_ASSERT_FALSE(parseJoyAxis("xx").has_value());
    TEST_ASSERT_FALSE(parseHat("north").has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_joystick_starts_neutral);
    RUN_TEST(test_buttons_set_and_clear_only_themselves);
    RUN_TEST(test_axis_values_are_clamped_to_the_report_range);
    RUN_TEST(test_runtime_button_numbers_are_checked);
    RUN_TEST(test_runtime_key_usages_are_checked);
    RUN_TEST(test_keys_go_down_and_up);
    RUN_TEST(test_default_build_has_one_joystick_per_unit);
    RUN_TEST(test_joysticks_are_independent);
    RUN_TEST(test_names_round_trip);
    RUN_TEST(test_unknown_names_and_disabled_joysticks_are_refused);
    return UNITY_END();
}
