// Unit A's USB device descriptor and strings (docs/usb_hid.md).
//
// The core starts USB before setup() (ARDUINO_USB_CDC_ON_BOOT), so USB.VID() and friends come too
// late. These replace the core's weak TinyUSB callbacks instead.

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "usb_identity.h"
#include "usb_stack.h"

namespace {

constexpr uint8_t kManufacturerIndex = 1;
constexpr uint8_t kProductIndex = 2;
constexpr uint8_t kSerialIndex = 3;

constexpr uint16_t kLanguageEnglishUs = 0x0409;

constexpr std::size_t kMaxStringLength = 32;
static_assert(sizeof(kUsbManufacturer) - 1 <= kMaxStringLength && sizeof(kUsbProduct) - 1 <= kMaxStringLength &&
              sizeof(kUsbSerialNumber) - 1 <= kMaxStringLength);

// Same class fields as the core's own descriptor: the USB serial needs the interface association.
const tusb_desc_device_t kDeviceDescriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = kUsbVendorId,
    .idProduct = kUsbProductId,
    .bcdDevice = kUsbDeviceRelease,
    .iManufacturer = kManufacturerIndex,
    .iProduct = kProductIndex,
    .iSerialNumber = kSerialIndex,
    .bNumConfigurations = 1,
};

std::string_view stringFor(uint8_t index) {
    switch (index) {
        case kManufacturerIndex:
            return kUsbManufacturer;
        case kSerialIndex:
            return kUsbSerialNumber;
        default:
            return kUsbProduct;  // the product and every interface string
    }
}

}  // namespace

extern "C" uint8_t const* tud_descriptor_device_cb(void) {
    return reinterpret_cast<uint8_t const*>(&kDeviceDescriptor);
}

// Called from the USB task, one string at a time. The buffer must outlive the transfer.
extern "C" uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t /*langid*/) {
    static uint16_t descriptor[1 + kMaxStringLength];
    std::size_t length = 0;
    if (index == 0) {
        descriptor[1] = kLanguageEnglishUs;
        length = 1;
    } else {
        for (const char c : stringFor(index)) {
            descriptor[1 + length++] = static_cast<uint8_t>(c);
        }
    }
    descriptor[0] = static_cast<uint16_t>((TUSB_DESC_STRING << 8) | (2 * length + 2));
    return descriptor;
}
