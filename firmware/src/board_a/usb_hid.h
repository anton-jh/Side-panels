#pragma once

#include <cstdint>

#include "hid_outputs.h"
#include "hid_report_sender.h"
#include "scan_time.h"

// Sends unit A's outputs to the PC as HID reports (FIRMWARE_PLAN.md §7.6, docs/usb_hid.md).
// Never waits for USB: while no PC is connected, nothing is sent and everything else runs.
class UsbHid {
public:
    // At most one report per call, only when the endpoint can take it right now.
    void poll(const Outputs& outputs, Micros now);

    // Whether the HID interface made it into the USB configuration (done before setup()).
    bool registered() const;
    bool mounted() const;
    bool suspended() const;
    uint32_t sentCount() const { return sender_.sentCount(); }
    uint32_t refusedCount() const { return sender_.refusedCount(); }

    // The outputs given to the last poll(): what is being reported.
    const Outputs& outputs() const { return outputs_; }

private:
    HidReportSender sender_;
    Outputs outputs_;
    bool connected_ = false;  // mounted and not suspended, as of the last poll
};
