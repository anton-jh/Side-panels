#include "hid_test_command.h"

#include <cinttypes>
#include <cstring>

#include "console_args.h"
#include "hid_names.h"

namespace {

void printUsage(TextOut& out) {
    out.print("usage: hid\n"
              "       hid manual <on|off>\n"
              "       hid btn <ja|jb> <1-128> <on|off>\n"
              "       hid axis <ja|jb> <x|y|z|rx|ry|rz|slider|dial> <0-32767>\n"
              "       hid hat <ja|jb> <up|up-right|right|down-right|down|down-left|left|up-left|centre>\n"
              "       hid key <usage 0x04-0xe7> <on|off>\n"
              "       hid clear\n");
}

void printJoystick(const Outputs& reported, Joystick joystick, TextOut& out) {
    const JoystickOutputs& outputs = reported.joystick(joystick);
    const char* name = joystickName(joystick);

    // Runs of pressed buttons as ranges ("1-8 12"), so all 128 fit in the console's output ring.
    out.printf("%-3s buttons     ", name);
    bool any = false;
    int n = 1;
    while (n <= JoyButton::kCount) {
        if (!outputs.button(*JoyButton::fromNumber(n))) {
            ++n;
            continue;
        }
        const int first = n;
        while (n + 1 <= JoyButton::kCount && outputs.button(*JoyButton::fromNumber(n + 1))) {
            ++n;
        }
        if (n == first) {
            out.printf("%d ", first);
        } else {
            out.printf("%d-%d ", first, n);
        }
        any = true;
        ++n;
    }
    out.print(any ? "\n" : "-\n");

    out.printf("%-3s axes        ", name);
    for (std::size_t i = 0; i < kNumJoyAxes; ++i) {
        const auto axis = static_cast<JoyAxis>(i);
        out.printf("%s=%u ", joyAxisName(axis), static_cast<unsigned>(outputs.axis(axis)));
    }
    out.print("\n");

    out.printf("%-3s hat         %s\n", name, hatName(outputs.hat()));
}

void printKeys(const Outputs& reported, TextOut& out) {
    out.print("keys            ");
    bool any = false;
    for (int usage = Key::kFirst; usage <= Key::kLast; ++usage) {
        if (reported.keyboard().isDown(*Key::fromUsage(usage))) {
            out.printf("0x%02x ", static_cast<unsigned>(usage));
            any = true;
        }
    }
    out.print(any ? "\n" : "-\n");
}

}  // namespace

void HidTestCommand::begin(Console& console) {
    console.add<&HidTestCommand::cmdHid>("hid", "USB HID status; set manual outputs", *this);
}

void HidTestCommand::cmdHid(CommandArgs args, TextOut& out) {
    if (args.size() == 1) {
        printStatus(out);
        return;
    }
    const char* sub = args[1];
    bool ok = false;
    if (std::strcmp(sub, "manual") == 0) {
        ok = setManual(args);
    } else if (std::strcmp(sub, "btn") == 0) {
        ok = setButton(args);
    } else if (std::strcmp(sub, "axis") == 0) {
        ok = setAxis(args);
    } else if (std::strcmp(sub, "hat") == 0) {
        ok = setHat(args);
    } else if (std::strcmp(sub, "key") == 0) {
        ok = setKey(args);
    } else if (std::strcmp(sub, "clear") == 0 && args.size() == 2) {
        manualOutputs_ = Outputs{};
        ok = true;
    }
    if (!ok) {
        printUsage(out);
    }
}

bool HidTestCommand::setManual(CommandArgs args) {
    if (args.size() != 3) {
        return false;
    }
    const auto on = parseOnOff(args[2]);
    if (!on) {
        return false;
    }
    manual_ = *on;
    return true;
}

bool HidTestCommand::setButton(CommandArgs args) {
    if (args.size() != 5) {
        return false;
    }
    const auto joystick = parseJoystick(args[2]);
    const auto number = parseNumber(args[3]);
    const auto button = number ? JoyButton::fromNumber(static_cast<int>(*number)) : std::nullopt;
    const auto on = parseOnOff(args[4]);
    if (!joystick || !button || !on) {
        return false;
    }
    manualOutputs_.joystick(*joystick).setButton(*button, *on);
    return true;
}

bool HidTestCommand::setAxis(CommandArgs args) {
    if (args.size() != 5) {
        return false;
    }
    const auto joystick = parseJoystick(args[2]);
    const auto axis = parseJoyAxis(args[3]);
    const auto value = parseNumber(args[4]);
    if (!joystick || !axis || !value || *value < 0 || *value > kAxisMax) {
        return false;
    }
    manualOutputs_.joystick(*joystick).setAxis(*axis, static_cast<uint16_t>(*value));
    return true;
}

bool HidTestCommand::setHat(CommandArgs args) {
    if (args.size() != 4) {
        return false;
    }
    const auto joystick = parseJoystick(args[2]);
    const auto hat = parseHat(args[3]);
    if (!joystick || !hat) {
        return false;
    }
    manualOutputs_.joystick(*joystick).setHat(*hat);
    return true;
}

bool HidTestCommand::setKey(CommandArgs args) {
    if (args.size() != 4) {
        return false;
    }
    const auto usage = parseNumber(args[2]);
    const auto key = usage ? Key::fromUsage(static_cast<int>(*usage)) : std::nullopt;
    const auto down = parseOnOff(args[3]);
    if (!key || !down) {
        return false;
    }
    manualOutputs_.keyboard().set(*key, *down);
    return true;
}

void HidTestCommand::printStatus(TextOut& out) const {
    out.printf("hid_registered  %s\n", usbHid_.registered() ? "yes" : "no");
    out.printf("usb_mounted     %s\n", usbHid_.mounted() ? "yes" : "no");
    out.printf("usb_suspended   %s\n", usbHid_.suspended() ? "yes" : "no");
    out.printf("hid_sent        %" PRIu32 "\n", usbHid_.sentCount());
    out.printf("hid_refused     %" PRIu32 "\n", usbHid_.refusedCount());
    out.printf("hid_source      %s\n", manual_ ? "manual" : "1:1");
    const Outputs& reported = usbHid_.outputs();
    for (const Joystick joystick : kJoysticks) {
        printJoystick(reported, joystick, out);
    }
    printKeys(reported, out);
}
