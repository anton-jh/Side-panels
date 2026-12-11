#include <unity.h>

#include <string>

#include "../support/string_out.h"
#include "inputs_view.h"

namespace {

using namespace terminals;

constexpr EncoderDef kEncoders[] = {{T(M1, 1), T(M1, 2)}};
constexpr RotaryDef kRotaries[] = {{{T(M2, 1), T(M2, 2), T(M2, 3), T(M2, 4), T(M2, 5), T(M2, 6)}}};
constexpr ScannerWiring kWiring{
    .numModules = 2,
    .encoders = kEncoders,
    .rotaries = kRotaries,
    .analog = {AnalogUse::Used, AnalogUse::Unused, AnalogUse::Used},
};

InputState baseState() {
    InputState s;
    s.numModules = 2;
    s.numEncoders = 1;
    return s;
}

void test_prints_every_field() {
    InputState s = baseState();
    s.ready = true;
    s.board[0] = 0b1000'1001;  // pins 1, 5, 8
    s.encoderCount[0] = -3;
    s.rotaryPos[0] = 11;
    s.analogMv[0] = 1183;
    s.analogMv[1] = 999;  // unused: not shown
    s.analogMv[2] = 7;
    s.diagnostics.invalidRotaryCodes = 2;
    s.diagnostics.linkRxErrors = 9;  // the link's, not shown here
    StringOut out;
    printInputs(s, kWiring, out);
    TEST_ASSERT_EQUAL_STRING("ready            yes\n"
                             "M1               1 5 8\n"
                             "M2               -\n"
                             "encoder 1        -3\n"
                             "rotary 1         12\n"
                             "ch 0             1183 mV\n"
                             "ch 2             7 mV\n"
                             "rotary_invalid   2\n"
                             "encoder_skipped  0\n"
                             "analog_order     0\n"
                             "scan_overruns    0\n",
                             out.text.c_str());
}

void test_unknown_rotary_shows_question_mark() {
    StringOut out;
    printInputs(baseState(), kWiring, out);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.text.find("rotary 1         ?\n"));
}

void test_no_changes_print_nothing() {
    StringOut out;
    printInputChanges(baseState(), baseState(), kWiring, 5, out);
    TEST_ASSERT_TRUE(out.text.empty());
}

void test_pin_changes_skip_encoder_and_rotary_pins() {
    InputState before = baseState();
    InputState after = baseState();
    after.board[0] = 0b1110'0000;  // pins 1, 2 (encoder) and 3
    before.board[1] = 0b1111'1100;  // rotary pins 1-6
    after.board[1] = 0b0000'0001;   // rotary pins released, pin 8 on
    StringOut out;
    printInputChanges(before, after, kWiring, 42, out);
    TEST_ASSERT_EQUAL_STRING("42 ms  M1 pin 3 on\n"
                             "42 ms  M2 pin 8 on\n",
                             out.text.c_str());
}

void test_pin_off() {
    InputState before = baseState();
    before.board[0] = 0b0001'0000;  // pin 4
    StringOut out;
    printInputChanges(before, baseState(), kWiring, 1, out);
    TEST_ASSERT_EQUAL_STRING("1 ms  M1 pin 4 off\n", out.text.c_str());
}

void test_encoder_rotary_analog_ready_and_diagnostic_changes() {
    InputState before = baseState();
    InputState after = baseState();
    after.ready = true;
    before.encoderCount[0] = 12;
    after.encoderCount[0] = 13;
    after.rotaryPos[0] = 3;
    before.analogMv[0] = 1183;
    after.analogMv[0] = 1190;
    after.analogMv[1] = 5;  // unused channel: not shown
    after.diagnostics.invalidRotaryCodes = 1;
    StringOut out;
    printInputChanges(before, after, kWiring, 7, out);
    TEST_ASSERT_EQUAL_STRING("7 ms  ready yes\n"
                             "7 ms  encoder 1  12 -> 13\n"
                             "7 ms  rotary 1  ? -> 4\n"
                             "7 ms  ch 0  1183 -> 1190 mV\n"
                             "7 ms  rotary_invalid  0 -> 1\n",
                             out.text.c_str());
}

void test_encoder_wraps() {
    InputState before = baseState();
    InputState after = baseState();
    before.encoderCount[0] = INT16_MAX;
    after.encoderCount[0] = INT16_MIN;
    StringOut out;
    printInputChanges(before, after, kWiring, 0, out);
    TEST_ASSERT_EQUAL_STRING("0 ms  encoder 1  32767 -> -32768\n", out.text.c_str());
}

void test_scanner_diagnostics_with_a_prefix() {
    InputDiagnostics d;
    d.encoderSkippedStates = 3;
    d.linkRxErrors = 9;
    StringOut out;
    printScannerDiagnostics(d, "b_", 18, out);
    TEST_ASSERT_EQUAL_STRING("b_rotary_invalid   0\n"
                             "b_encoder_skipped  3\n"
                             "b_analog_order     0\n"
                             "b_scan_overruns    0\n",
                             out.text.c_str());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_prints_every_field);
    RUN_TEST(test_unknown_rotary_shows_question_mark);
    RUN_TEST(test_no_changes_print_nothing);
    RUN_TEST(test_pin_changes_skip_encoder_and_rotary_pins);
    RUN_TEST(test_pin_off);
    RUN_TEST(test_encoder_rotary_analog_ready_and_diagnostic_changes);
    RUN_TEST(test_encoder_wraps);
    RUN_TEST(test_scanner_diagnostics_with_a_prefix);
    return UNITY_END();
}
