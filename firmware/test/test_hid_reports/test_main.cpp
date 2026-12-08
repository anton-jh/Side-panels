#include <unity.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

#include "hid_reports.h"

namespace {

// A minimal HID report descriptor walker: enough to check the descriptor against the packers.
struct DescriptorSummary {
    bool wellFormed = true;
    int topLevelCollections = 0;
    std::vector<uint8_t> reportIdsInOrder;          // one per top-level collection
    std::map<uint8_t, std::size_t> inputBits;       // per report ID
    bool rangesValid = true;                        // logical min <= max on every data input
};

int32_t signedValue(uint32_t raw, int size) {
    if (size == 1) return static_cast<int8_t>(raw);
    if (size == 2) return static_cast<int16_t>(raw);
    return static_cast<int32_t>(raw);
}

DescriptorSummary walk(const uint8_t* data, std::size_t length) {
    DescriptorSummary summary;
    int depth = 0;
    uint8_t reportId = 0;
    uint32_t reportSize = 0;
    uint32_t reportCount = 0;
    int32_t logicalMin = 0;
    int32_t logicalMax = 0;
    bool collectionHasId = false;

    std::size_t at = 0;
    while (at < length) {
        const uint8_t prefix = data[at++];
        if (prefix == 0xFE) {  // long items are never used here
            summary.wellFormed = false;
            return summary;
        }
        const int size = (prefix & 3) == 3 ? 4 : (prefix & 3);
        if (at + static_cast<std::size_t>(size) > length) {
            summary.wellFormed = false;
            return summary;
        }
        uint32_t value = 0;
        for (int i = 0; i < size; ++i) {
            value |= static_cast<uint32_t>(data[at + static_cast<std::size_t>(i)]) << (8 * i);
        }
        at += static_cast<std::size_t>(size);

        const uint8_t item = prefix & 0xFC;
        switch (item) {
            case 0xA0:  // Collection
                if (depth == 0) {
                    ++summary.topLevelCollections;
                    collectionHasId = false;
                }
                ++depth;
                break;
            case 0xC0:  // End Collection
                if (depth == 0) summary.wellFormed = false;
                --depth;
                if (depth == 0 && !collectionHasId) summary.wellFormed = false;
                break;
            case 0x84:  // Report ID
                reportId = static_cast<uint8_t>(value);
                if (depth == 1 && !collectionHasId) {
                    summary.reportIdsInOrder.push_back(reportId);
                    collectionHasId = true;
                }
                break;
            case 0x74: reportSize = value; break;
            case 0x94: reportCount = value; break;
            case 0x14: logicalMin = signedValue(value, size); break;
            case 0x24: logicalMax = signedValue(value, size); break;
            case 0x80:  // Input
                if (depth == 0 || reportId == 0) summary.wellFormed = false;
                summary.inputBits[reportId] += reportSize * reportCount;
                if ((value & 0x01) == 0 && logicalMin > logicalMax) summary.rangesValid = false;
                break;
            default:
                break;
        }
    }
    if (depth != 0) summary.wellFormed = false;
    return summary;
}

void test_descriptor_is_well_formed_with_one_collection_per_report() {
    const DescriptorSummary summary = walk(kReportDescriptor.data(), kReportDescriptor.size());
    TEST_ASSERT_TRUE(summary.wellFormed);
    TEST_ASSERT_TRUE(summary.rangesValid);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(kNumReports), summary.topLevelCollections);
}

void test_descriptor_matches_the_packed_reports() {
    const DescriptorSummary summary = walk(kReportDescriptor.data(), kReportDescriptor.size());
    const auto reports = packReports(Outputs{});
    TEST_ASSERT_EQUAL_size_t(reports.size(), summary.reportIdsInOrder.size());
    TEST_ASSERT_EQUAL_size_t(reports.size(), summary.inputBits.size());
    for (std::size_t i = 0; i < reports.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT8(reports[i].id.value, summary.reportIdsInOrder[i]);
        TEST_ASSERT_EQUAL_size_t(reports[i].length * 8u, summary.inputBits.at(reports[i].id.value));
    }
}

void test_reports_are_in_descriptor_order_with_fixed_ids() {
    const auto reports = packReports(Outputs{});
    TEST_ASSERT_EQUAL_size_t(3, reports.size());
    TEST_ASSERT_EQUAL_UINT8(1, reports[0].id.value);  // JA
    TEST_ASSERT_EQUAL_UINT8(2, reports[1].id.value);  // JB
    TEST_ASSERT_EQUAL_UINT8(5, reports[2].id.value);  // keyboard
    TEST_ASSERT_EQUAL_UINT8(33, reports[0].length);
    TEST_ASSERT_EQUAL_UINT8(8, reports[2].length);
}

void test_button_bit_order() {
    JoystickOutputs joystick;
    joystick.setButton(JoyButton{1}, true);
    joystick.setButton(JoyButton{8}, true);
    joystick.setButton(JoyButton{9}, true);
    joystick.setButton(JoyButton{128}, true);
    const PackedReport report = packJoystick(ReportId{1}, joystick);
    TEST_ASSERT_EQUAL_HEX8(0x81, report.bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x01, report.bytes[1]);
    for (std::size_t i = 2; i < 15; ++i) TEST_ASSERT_EQUAL_HEX8(0x00, report.bytes[i]);
    TEST_ASSERT_EQUAL_HEX8(0x80, report.bytes[15]);
}

void test_axes_are_little_endian_in_usage_order() {
    JoystickOutputs joystick;
    joystick.setAxis(JoyAxis::X, 0x1234);
    joystick.setAxis(JoyAxis::Dial, kAxisMax);
    const PackedReport report = packJoystick(ReportId{1}, joystick);
    TEST_ASSERT_EQUAL_HEX8(0x34, report.bytes[16]);
    TEST_ASSERT_EQUAL_HEX8(0x12, report.bytes[17]);
    TEST_ASSERT_EQUAL_HEX8(0x00, report.bytes[18]);  // Y at centre: 16384 = 0x4000
    TEST_ASSERT_EQUAL_HEX8(0x40, report.bytes[19]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, report.bytes[30]);
    TEST_ASSERT_EQUAL_HEX8(0x7F, report.bytes[31]);
}

void test_hat_values_and_null_state() {
    JoystickOutputs joystick;
    TEST_ASSERT_EQUAL_HEX8(kHatNull, packJoystick(ReportId{1}, joystick).bytes[32]);
    joystick.setHat(HatDirection::Up);
    TEST_ASSERT_EQUAL_HEX8(0, packJoystick(ReportId{1}, joystick).bytes[32]);
    joystick.setHat(HatDirection::Down);
    TEST_ASSERT_EQUAL_HEX8(4, packJoystick(ReportId{1}, joystick).bytes[32]);
    joystick.setHat(HatDirection::UpLeft);
    TEST_ASSERT_EQUAL_HEX8(7, packJoystick(ReportId{1}, joystick).bytes[32]);
}

void test_empty_keyboard_report_is_all_zero() {
    const PackedReport report = packKeyboard(KeyboardOutputs{});
    for (std::size_t i = 0; i < kKeyboardReportSize; ++i) TEST_ASSERT_EQUAL_HEX8(0, report.bytes[i]);
}

void test_keyboard_modifiers_and_keys() {
    KeyboardOutputs keyboard;
    keyboard.set(Key{0xE0}, true);  // left Ctrl
    keyboard.set(Key{0xE7}, true);  // right GUI
    keyboard.set(Key{0x16}, true);  // S
    keyboard.set(Key{0x04}, true);  // A
    keyboard.set(Key{0x73}, true);  // F24
    const PackedReport report = packKeyboard(keyboard);
    TEST_ASSERT_EQUAL_HEX8(0x81, report.bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, report.bytes[1]);
    TEST_ASSERT_EQUAL_HEX8(0x04, report.bytes[2]);  // ascending usage order
    TEST_ASSERT_EQUAL_HEX8(0x16, report.bytes[3]);
    TEST_ASSERT_EQUAL_HEX8(0x73, report.bytes[4]);
    TEST_ASSERT_EQUAL_HEX8(0x00, report.bytes[5]);
    TEST_ASSERT_EQUAL_HEX8(0x00, report.bytes[7]);
}

void test_six_keys_fit_and_seven_give_rollover() {
    KeyboardOutputs keyboard;
    keyboard.set(Key{0xE1}, true);  // left Shift: modifiers don't use a slot
    for (int usage = 0x04; usage < 0x04 + 6; ++usage) keyboard.set(*Key::fromUsage(usage), true);
    PackedReport report = packKeyboard(keyboard);
    for (std::size_t i = 0; i < 6; ++i) TEST_ASSERT_EQUAL_HEX8(0x04 + i, report.bytes[2 + i]);

    keyboard.set(Key{0xDF}, true);
    report = packKeyboard(keyboard);
    TEST_ASSERT_EQUAL_HEX8(0x02, report.bytes[0]);  // modifiers still reported
    for (std::size_t i = 0; i < 6; ++i) TEST_ASSERT_EQUAL_HEX8(0x01, report.bytes[2 + i]);
}

void test_each_report_carries_its_own_joystick() {
    Outputs outputs;
    outputs.joystick(Joystick::B).setButton(JoyButton{2}, true);
    outputs.keyboard().set(Key{0x05}, true);
    const auto reports = packReports(outputs);
    TEST_ASSERT_EQUAL_HEX8(0x00, reports[0].bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x02, reports[1].bytes[0]);
    TEST_ASSERT_EQUAL_HEX8(0x05, reports[2].bytes[2]);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_descriptor_is_well_formed_with_one_collection_per_report);
    RUN_TEST(test_descriptor_matches_the_packed_reports);
    RUN_TEST(test_reports_are_in_descriptor_order_with_fixed_ids);
    RUN_TEST(test_button_bit_order);
    RUN_TEST(test_axes_are_little_endian_in_usage_order);
    RUN_TEST(test_hat_values_and_null_state);
    RUN_TEST(test_empty_keyboard_report_is_all_zero);
    RUN_TEST(test_keyboard_modifiers_and_keys);
    RUN_TEST(test_six_keys_fit_and_seven_give_rollover);
    RUN_TEST(test_each_report_carries_its_own_joystick);
    return UNITY_END();
}
