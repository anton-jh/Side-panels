#include "hid_names.h"

#include <array>
#include <cstddef>

namespace {

constexpr std::array<const char*, kMaxJoysticks> kJoystickNames = {"ja", "jb", "ja2", "jb2"};
constexpr std::array<const char*, kNumJoyAxes> kAxisNames = {"x", "y", "z", "rx", "ry", "rz", "slider", "dial"};
constexpr std::array<const char*, 9> kHatNames = {"up",        "up-right", "right", "down-right", "down",
                                                  "down-left", "left",     "up-left", "centre"};
static_assert(static_cast<std::size_t>(HatDirection::Centred) + 1 == kHatNames.size());

template <typename Enum, std::size_t N>
std::optional<Enum> find(const std::array<const char*, N>& names, std::string_view name) {
    for (std::size_t i = 0; i < N; ++i) {
        if (name == names[i]) {
            return static_cast<Enum>(i);
        }
    }
    return std::nullopt;
}

}  // namespace

const char* joystickName(Joystick joystick) {
    return kJoystickNames[static_cast<std::size_t>(joystick)];
}

const char* joyAxisName(JoyAxis axis) {
    return kAxisNames[static_cast<std::size_t>(axis)];
}

const char* hatName(HatDirection direction) {
    return kHatNames[static_cast<std::size_t>(direction)];
}

std::optional<Joystick> parseJoystick(std::string_view name) {
    const std::optional<Joystick> joystick = find<Joystick>(kJoystickNames, name);
    if (joystick && !isEnabled(*joystick)) {
        return std::nullopt;
    }
    return joystick;
}

std::optional<JoyAxis> parseJoyAxis(std::string_view name) {
    return find<JoyAxis>(kAxisNames, name);
}

std::optional<HatDirection> parseHat(std::string_view name) {
    return find<HatDirection>(kHatNames, name);
}
