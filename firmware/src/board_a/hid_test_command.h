#pragma once

#include "command_table.h"
#include "console.h"
#include "hid_outputs.h"
#include "text_out.h"
#include "usb_hid.h"

// The console `hid` command: USB HID status, and manual outputs set by hand to test the HID reports
// without any inputs. While `hid manual on`, they are reported instead of the mapped inputs
// (docs/console.md, docs/usb_hid.md).
class HidTestCommand {
public:
    explicit HidTestCommand(const UsbHid& usbHid) : usbHid_(usbHid) {}

    void begin(Console& console);

    // The manual outputs if `hid manual on`, otherwise the mapped ones.
    const Outputs& select(const Outputs& mapped) const { return manual_ ? manualOutputs_ : mapped; }

private:
    void cmdHid(CommandArgs args, TextOut& out);
    void printStatus(TextOut& out) const;

    bool setManual(CommandArgs args);
    bool setButton(CommandArgs args);
    bool setAxis(CommandArgs args);
    bool setHat(CommandArgs args);
    bool setKey(CommandArgs args);

    const UsbHid& usbHid_;
    bool manual_ = false;
    Outputs manualOutputs_;
};
