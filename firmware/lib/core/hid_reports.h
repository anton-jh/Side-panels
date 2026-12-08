#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "hid_outputs.h"

// The HID report descriptor and the input reports that match it (FIRMWARE_PLAN.md §7.6,
// docs/usb_hid.md). One HID interface, one top-level collection per joystick, then the keyboard.

struct ReportId {
    uint8_t value = 0;

    constexpr bool operator==(const ReportId&) const = default;
};

// Fixed per joystick, whether or not JA2/JB2 are enabled: 1 = JA, 2 = JB, 3 = JA2, 4 = JB2.
constexpr ReportId reportIdOf(Joystick joystick) {
    return ReportId{static_cast<uint8_t>(1 + static_cast<uint8_t>(joystick))};
}
inline constexpr ReportId kKeyboardReportId{5};

// Report sizes without the report ID byte, which goes in front on the wire.
inline constexpr std::size_t kJoystickReportSize = JoystickOutputs::kButtonBytes + 2 * kNumJoyAxes + 1;
inline constexpr std::size_t kKeyboardReportSize = 8;  // modifiers, reserved, 6 keys
inline constexpr std::size_t kMaxReportSize = kJoystickReportSize;
inline constexpr std::size_t kKeyboardKeySlots = 6;

// The interrupt IN endpoint's packet size at full speed; every report plus its ID must fit.
inline constexpr std::size_t kHidEndpointSize = 64;
static_assert(1 + kMaxReportSize <= kHidEndpointSize);
static_assert(kKeyboardReportSize <= kMaxReportSize);

// Hat value in the report while centred: outside the logical range 0..7, so the host reads null.
inline constexpr uint8_t kHatNull = 8;

namespace hid_descriptor_detail {

template <typename... Bytes>
constexpr std::array<uint8_t, sizeof...(Bytes)> bytes(Bytes... values) {
    return {static_cast<uint8_t>(values)...};
}

constexpr auto joystickCollection(ReportId id) {
    return bytes(
        0x05, 0x01,              // Usage Page (Generic Desktop)
        0x09, 0x04,              // Usage (Joystick)
        0xA1, 0x01,              // Collection (Application)
        0x85, id.value,          //   Report ID
        0x05, 0x09,              //   Usage Page (Button)
        0x19, 0x01,              //   Usage Minimum (1)
        0x29, 0x80,              //   Usage Maximum (128)
        0x15, 0x00,              //   Logical Minimum (0)
        0x25, 0x01,              //   Logical Maximum (1)
        0x75, 0x01,              //   Report Size (1)
        0x95, 0x80,              //   Report Count (128)
        0x81, 0x02,              //   Input (Data, Variable, Absolute)
        0x05, 0x01,              //   Usage Page (Generic Desktop)
        0x09, 0x30, 0x09, 0x31,  //   Usage (X), Usage (Y)
        0x09, 0x32, 0x09, 0x33,  //   Usage (Z), Usage (Rx)
        0x09, 0x34, 0x09, 0x35,  //   Usage (Ry), Usage (Rz)
        0x09, 0x36, 0x09, 0x37,  //   Usage (Slider), Usage (Dial)
        0x15, 0x00,              //   Logical Minimum (0)
        0x26, 0xFF, 0x7F,        //   Logical Maximum (32767)
        0x75, 0x10,              //   Report Size (16)
        0x95, 0x08,              //   Report Count (8)
        0x81, 0x02,              //   Input (Data, Variable, Absolute)
        0x09, 0x39,              //   Usage (Hat Switch)
        0x15, 0x00,              //   Logical Minimum (0)
        0x25, 0x07,              //   Logical Maximum (7)
        0x35, 0x00,              //   Physical Minimum (0)
        0x46, 0x3B, 0x01,        //   Physical Maximum (315)
        0x65, 0x14,              //   Unit (degrees)
        0x75, 0x04,              //   Report Size (4)
        0x95, 0x01,              //   Report Count (1)
        0x81, 0x42,              //   Input (Data, Variable, Absolute, Null State)
        0x45, 0x00,              //   Physical Maximum (0): global items carry into the next collection
        0x65, 0x00,              //   Unit (none)
        0x75, 0x04,              //   Report Size (4)
        0x95, 0x01,              //   Report Count (1)
        0x81, 0x03,              //   Input (Constant): pads the hat byte
        0xC0                     // End Collection
    );
}

constexpr auto keyboardCollection() {
    return bytes(
        0x05, 0x01,              // Usage Page (Generic Desktop)
        0x09, 0x06,              // Usage (Keyboard)
        0xA1, 0x01,              // Collection (Application)
        0x85, kKeyboardReportId.value,  // Report ID
        0x05, 0x07,              //   Usage Page (Keyboard/Keypad)
        0x19, 0xE0,              //   Usage Minimum (left Ctrl)
        0x29, 0xE7,              //   Usage Maximum (right GUI)
        0x15, 0x00,              //   Logical Minimum (0)
        0x25, 0x01,              //   Logical Maximum (1)
        0x75, 0x01,              //   Report Size (1)
        0x95, 0x08,              //   Report Count (8)
        0x81, 0x02,              //   Input (Data, Variable, Absolute): modifiers
        0x75, 0x08,              //   Report Size (8)
        0x95, 0x01,              //   Report Count (1)
        0x81, 0x03,              //   Input (Constant): reserved byte
        0x19, 0x00,              //   Usage Minimum (0)
        0x29, 0xE7,              //   Usage Maximum (0xE7)
        0x15, 0x00,              //   Logical Minimum (0)
        0x26, 0xE7, 0x00,        //   Logical Maximum (0xE7)
        0x75, 0x08,              //   Report Size (8)
        0x95, 0x06,              //   Report Count (6)
        0x81, 0x00,              //   Input (Data, Array): keys
        0xC0                     // End Collection
    );
}

}  // namespace hid_descriptor_detail

// Joysticks in kJoysticks order, then the keyboard. Collections that may be added later go after
// the existing ones, so the existing joysticks keep their place.
inline constexpr auto kReportDescriptor = [] {
    using namespace hid_descriptor_detail;
    constexpr std::size_t kJoystickSize = joystickCollection(ReportId{}).size();
    constexpr std::size_t kKeyboardSize = keyboardCollection().size();
    std::array<uint8_t, kJoystickSize * kNumJoysticks + kKeyboardSize> descriptor{};
    std::size_t at = 0;
    for (const Joystick joystick : kJoysticks) {
        for (const uint8_t byte : joystickCollection(reportIdOf(joystick))) {
            descriptor[at++] = byte;
        }
    }
    for (const uint8_t byte : keyboardCollection()) {
        descriptor[at++] = byte;
    }
    return descriptor;
}();

// One input report, ready for the endpoint.
struct PackedReport {
    ReportId id{};
    uint8_t length = 0;
    std::array<uint8_t, kMaxReportSize> bytes{};

    std::span<const uint8_t> payload() const { return {bytes.data(), length}; }

    bool operator==(const PackedReport&) const = default;
};

inline constexpr std::size_t kNumReports = kNumJoysticks + 1;

// 16 bytes buttons, 8 axes as 16-bit little-endian, then the hat in the low 4 bits.
PackedReport packJoystick(ReportId id, const JoystickOutputs& joystick);

// More than 6 keys (modifiers not counted) fill every slot with ErrorRollOver (0x01), as the HID
// spec asks, instead of picking 6 of them.
PackedReport packKeyboard(const KeyboardOutputs& keyboard);

// Every report the descriptor declares, in descriptor order.
std::array<PackedReport, kNumReports> packReports(const Outputs& outputs);
