#include "joystick_outputs.h"

#include <algorithm>

void JoystickOutputs::setButton(JoyButton button, bool on) {
    const std::size_t index = button.number() - 1u;
    const auto mask = static_cast<uint8_t>(1u << (index % 8));
    uint8_t& byte = buttons_[index / 8];
    byte = static_cast<uint8_t>(on ? (byte | mask) : (byte & ~mask));
}

bool JoystickOutputs::button(JoyButton button) const {
    const std::size_t index = button.number() - 1u;
    return (buttons_[index / 8] >> (index % 8) & 1u) != 0;
}

void JoystickOutputs::setAxis(JoyAxis axis, uint16_t value) {
    axes_[static_cast<std::size_t>(axis)] = std::min(value, kAxisMax);
}
