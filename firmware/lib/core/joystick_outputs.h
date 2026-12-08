#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// What one HID joystick reports: 128 buttons, 8 axes, one hat (FIRMWARE_PLAN.md §7.6,
// docs/usb_hid.md).

// Not constexpr: reaching it while evaluating a consteval function is a compile error.
void joyButtonOutOfRange();

// A joystick button, 1..128. JoyButton{129} doesn't compile; runtime numbers (console) go
// through fromNumber().
class JoyButton {
public:
    static constexpr int kCount = 128;

    consteval explicit JoyButton(int number) : number_(static_cast<uint8_t>(number)) {
        if (number < 1 || number > kCount) {
            joyButtonOutOfRange();
        }
    }

    static constexpr std::optional<JoyButton> fromNumber(int number) {
        if (number < 1 || number > kCount) {
            return std::nullopt;
        }
        return JoyButton(Checked{}, static_cast<uint8_t>(number));
    }

    constexpr uint8_t number() const { return number_; }

    constexpr bool operator==(const JoyButton&) const = default;

private:
    struct Checked {};
    constexpr JoyButton(Checked, uint8_t number) : number_(number) {}

    uint8_t number_;
};

// In report order: the HID usages X, Y, Z, Rx, Ry, Rz, Slider, Dial.
enum class JoyAxis : uint8_t { X, Y, Z, Rx, Ry, Rz, Slider, Dial };
inline constexpr std::size_t kNumJoyAxes = 8;

// Logical range of every axis in the report: 15 bits, so no game misreads it as signed.
inline constexpr uint16_t kAxisMax = 32767;
inline constexpr uint16_t kAxisCentre = 16384;

// Clockwise from up. The report sends Up..UpLeft as 0..7 and Centred as the null state.
enum class HatDirection : uint8_t { Up, UpRight, Right, DownRight, Down, DownLeft, Left, UpLeft, Centred };

class JoystickOutputs {
public:
    static constexpr std::size_t kButtonBytes = JoyButton::kCount / 8;

    void setButton(JoyButton button, bool on);
    bool button(JoyButton button) const;

    // Values above kAxisMax are clamped.
    void setAxis(JoyAxis axis, uint16_t value);
    uint16_t axis(JoyAxis axis) const { return axes_[static_cast<std::size_t>(axis)]; }

    void setHat(HatDirection direction) { hat_ = direction; }
    HatDirection hat() const { return hat_; }

    // Button n is bit (n - 1) % 8 of byte (n - 1) / 8, as in the report.
    const std::array<uint8_t, kButtonBytes>& buttonBits() const { return buttons_; }

    bool operator==(const JoystickOutputs&) const = default;

private:
    std::array<uint8_t, kButtonBytes> buttons_{};
    std::array<uint16_t, kNumJoyAxes> axes_{kAxisCentre, kAxisCentre, kAxisCentre, kAxisCentre,
                                            kAxisCentre, kAxisCentre, kAxisCentre, kAxisCentre};
    HatDirection hat_ = HatDirection::Centred;
};
