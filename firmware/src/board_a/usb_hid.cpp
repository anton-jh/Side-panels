#include "usb_hid.h"

#include <cstring>
#include <span>

#include "hid_reports.h"
#include "usb_identity.h"
#include "usb_stack.h"

namespace {

constexpr uint8_t kHidInstance = 0;
constexpr uint8_t kPollIntervalMs = 1;

// Writes the HID interface into the configuration descriptor: one interrupt IN endpoint, no OUT
// endpoint (the descriptor has no output reports).
uint16_t writeHidInterface(uint8_t* dst, uint8_t* interfaceNumber) {
    const uint8_t endpointIn = tinyusb_get_free_in_endpoint();
    if (endpointIn == 0) {
        return 0;
    }
    const uint8_t stringIndex = tinyusb_add_string_descriptor(kUsbProduct);
    const uint8_t descriptor[TUD_HID_DESC_LEN] = {
        TUD_HID_DESCRIPTOR(*interfaceNumber, stringIndex, HID_ITF_PROTOCOL_NONE, kReportDescriptor.size(),
                           static_cast<uint8_t>(0x80 | endpointIn), kHidEndpointSize, kPollIntervalMs)};
    *interfaceNumber += 1;
    std::memcpy(dst, descriptor, sizeof(descriptor));
    return sizeof(descriptor);
}

// The core builds the USB configuration before setup() runs (ARDUINO_USB_CDC_ON_BOOT), so the
// interface is registered during static initialisation, as the core does for its USB serial.
const bool hidInterfaceRegistered =
    tinyusb_enable_interface(USB_INTERFACE_HID, TUD_HID_DESC_LEN, writeHidInterface) == ESP_OK;

bool queueReport(ReportId id, std::span<const uint8_t> payload) {
    return tud_hid_n_report(kHidInstance, id.value, payload.data(), static_cast<uint16_t>(payload.size()));
}

}  // namespace

// TinyUSB callbacks, replacing the core's weak ones. They run in the USB task and only read
// constants.
extern "C" uint8_t const* tud_hid_descriptor_report_cb(uint8_t /*instance*/) {
    return kReportDescriptor.data();
}

// Input reports go over the endpoint only; a GET_REPORT request is stalled.
extern "C" uint16_t tud_hid_get_report_cb(uint8_t /*instance*/, uint8_t /*reportId*/, hid_report_type_t /*type*/,
                                          uint8_t* /*buffer*/, uint16_t /*length*/) {
    return 0;
}

// There are no output or feature reports.
extern "C" void tud_hid_set_report_cb(uint8_t /*instance*/, uint8_t /*reportId*/, hid_report_type_t /*type*/,
                                      uint8_t const* /*buffer*/, uint16_t /*length*/) {}

void UsbHid::poll(const Outputs& outputs, Micros now) {
    outputs_ = outputs;

    // A host that (re)connected or resumed may not know the state: send everything once.
    const bool connected = tud_ready();
    if (connected && !connected_) {
        sender_.resendAll();
    }
    connected_ = connected;

    if (connected && tud_hid_n_ready(kHidInstance)) {
        sender_.poll(outputs, now, queueReport);
    }
}

bool UsbHid::registered() const {
    return hidInterfaceRegistered;
}

bool UsbHid::mounted() const {
    return tud_mounted();
}

bool UsbHid::suspended() const {
    return tud_suspended();
}
