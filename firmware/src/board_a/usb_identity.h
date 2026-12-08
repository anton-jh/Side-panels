#pragma once

#include <cstdint>

// How unit A presents itself on USB (docs/usb_hid.md). Games store bindings per device, so change
// these only on purpose.

// pid.codes' range for private and test use.
inline constexpr uint16_t kUsbVendorId = 0x1209;
inline constexpr uint16_t kUsbProductId = 0x0001;
// Raise when the HID report descriptor changes, so Windows doesn't keep using its cached copy.
inline constexpr uint16_t kUsbDeviceRelease = 0x0100;

inline constexpr char kUsbManufacturer[] = "anton-jh";
// Also every interface string: Windows names each HID device after its interface string.
inline constexpr char kUsbProduct[] = "Side Panel";
// Fixed, so Windows sees the same device on any USB port and after a module swap.
inline constexpr char kUsbSerialNumber[] = "1";
