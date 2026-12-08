#pragma once

#include "command_table.h"
#include "console.h"
#include "hid_outputs.h"
#include "text_out.h"
#include "usb_hid.h"

// The console `hid` command: USB HID status, and outputs set by hand to test the HID reports
// without any inputs (docs/console.md, docs/usb_hid.md).
class HidTestCommand {
public:
    explicit HidTestCommand(const UsbHid& usbHid) : usbHid_(usbHid) {}

    void begin(Console& console);

    const Outputs& outputs() const { return outputs_; }

private:
    void cmdHid(CommandArgs args, TextOut& out);
    void printStatus(TextOut& out) const;
    void printJoystick(Joystick joystick, TextOut& out) const;
    void printKeys(TextOut& out) const;

    bool setButton(CommandArgs args);
    bool setAxis(CommandArgs args);
    bool setHat(CommandArgs args);
    bool setKey(CommandArgs args);

    const UsbHid& usbHid_;
    Outputs outputs_;
};
