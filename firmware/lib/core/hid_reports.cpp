#include "hid_reports.h"

namespace {

constexpr uint8_t kErrorRollOver = 0x01;

// The bitmap byte holding usages 0xE0..0xE7, which is exactly the report's modifier byte.
constexpr std::size_t kModifierByte = Key::kFirstModifier / 8;
static_assert(Key::kFirstModifier % 8 == 0 && Key::kLast == Key::kFirstModifier + 7);

}  // namespace

PackedReport packJoystick(ReportId id, const JoystickOutputs& joystick) {
    PackedReport report{.id = id, .length = static_cast<uint8_t>(kJoystickReportSize)};
    std::size_t at = 0;
    for (const uint8_t byte : joystick.buttonBits()) {
        report.bytes[at++] = byte;
    }
    for (std::size_t i = 0; i < kNumJoyAxes; ++i) {
        const uint16_t value = joystick.axis(static_cast<JoyAxis>(i));
        report.bytes[at++] = static_cast<uint8_t>(value & 0xFF);
        report.bytes[at++] = static_cast<uint8_t>(value >> 8);
    }
    const HatDirection hat = joystick.hat();
    report.bytes[at] = hat == HatDirection::Centred ? kHatNull : static_cast<uint8_t>(hat);
    return report;
}

PackedReport packKeyboard(const KeyboardOutputs& keyboard) {
    PackedReport report{.id = kKeyboardReportId, .length = static_cast<uint8_t>(kKeyboardReportSize)};
    const auto& bitmap = keyboard.bitmap();
    report.bytes[0] = bitmap[kModifierByte];

    std::size_t slot = 0;
    for (std::size_t byteIndex = 0; byteIndex < kModifierByte; ++byteIndex) {
        const uint8_t byte = bitmap[byteIndex];
        for (uint8_t bit = 0; byte != 0 && bit < 8; ++bit) {
            if ((byte >> bit & 1u) == 0) {
                continue;
            }
            if (slot == kKeyboardKeySlots) {
                for (std::size_t i = 0; i < kKeyboardKeySlots; ++i) {
                    report.bytes[2 + i] = kErrorRollOver;
                }
                return report;
            }
            report.bytes[2 + slot++] = static_cast<uint8_t>(byteIndex * 8 + bit);
        }
    }
    return report;
}

std::array<PackedReport, kNumReports> packReports(const Outputs& outputs) {
    std::array<PackedReport, kNumReports> reports{};
    std::size_t at = 0;
    for (const Joystick joystick : kJoysticks) {
        reports[at++] = packJoystick(reportIdOf(joystick), outputs.joystick(joystick));
    }
    reports[at] = packKeyboard(outputs.keyboard());
    return reports;
}
