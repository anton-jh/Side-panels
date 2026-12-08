#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "joystick_outputs.h"
#include "keyboard_outputs.h"

// Everything unit A reports over USB (FIRMWARE_PLAN.md §7.6, docs/usb_hid.md).

// Joysticks per unit: 1, or 2 to add a second controller (JA2/JB2) when 128 buttons are not
// enough. Changing one changes the USB descriptor: games may need their bindings redone.
inline constexpr int kControllersA = 1;
inline constexpr int kControllersB = 1;
static_assert(kControllersA == 1 || kControllersA == 2);
static_assert(kControllersB == 1 || kControllersB == 2);

// JA, JB = unit A's and unit B's joystick. A2 and B2 exist only when enabled above.
enum class Joystick : uint8_t { A, B, A2, B2 };
inline constexpr std::size_t kMaxJoysticks = 4;

constexpr bool isEnabled(Joystick joystick) {
    switch (joystick) {
        case Joystick::A:
        case Joystick::B:
            return true;
        case Joystick::A2:
            return kControllersA == 2;
        case Joystick::B2:
            return kControllersB == 2;
    }
    return false;
}

inline constexpr std::size_t kNumJoysticks = static_cast<std::size_t>(kControllersA + kControllersB);

// The enabled joysticks, in descriptor order.
inline constexpr std::array<Joystick, kNumJoysticks> kJoysticks = [] {
    std::array<Joystick, kNumJoysticks> list{};
    std::size_t count = 0;
    for (const Joystick joystick : {Joystick::A, Joystick::B, Joystick::A2, Joystick::B2}) {
        if (isEnabled(joystick)) {
            list[count++] = joystick;
        }
    }
    return list;
}();

// Joysticks that are not enabled can be written but are never reported.
class Outputs {
public:
    JoystickOutputs& joystick(Joystick joystick) { return joysticks_[static_cast<std::size_t>(joystick)]; }
    const JoystickOutputs& joystick(Joystick joystick) const {
        return joysticks_[static_cast<std::size_t>(joystick)];
    }

    KeyboardOutputs& keyboard() { return keyboard_; }
    const KeyboardOutputs& keyboard() const { return keyboard_; }

    bool operator==(const Outputs&) const = default;

private:
    std::array<JoystickOutputs, kMaxJoysticks> joysticks_{};
    KeyboardOutputs keyboard_{};
};
