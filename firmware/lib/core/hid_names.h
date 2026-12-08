#pragma once

#include <optional>
#include <string_view>

#include "hid_outputs.h"

// Names of the HID outputs, as typed and shown on the console (docs/console.md).

const char* joystickName(Joystick joystick);  // ja, jb, ja2, jb2
const char* joyAxisName(JoyAxis axis);        // x, y, z, rx, ry, rz, slider, dial
const char* hatName(HatDirection direction);  // up, up-right, ..., up-left, centre

// Only enabled joysticks.
std::optional<Joystick> parseJoystick(std::string_view name);
std::optional<JoyAxis> parseJoyAxis(std::string_view name);
std::optional<HatDirection> parseHat(std::string_view name);
