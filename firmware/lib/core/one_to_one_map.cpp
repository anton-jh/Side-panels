#include "one_to_one_map.h"

#include <algorithm>
#include <optional>

namespace {

static_assert(kNumAnalog == kNumJoyAxes);

constexpr JoyAxis axisAt(std::size_t index) { return static_cast<JoyAxis>(index); }

void press(JoystickOutputs& joystick, std::size_t number) {
    if (const std::optional<JoyButton> button = JoyButton::fromNumber(static_cast<int>(number))) {
        joystick.setButton(*button, true);
    }
}

uint16_t analogAxis(uint16_t mv) {
    constexpr uint32_t fullScale = OneToOneJoystick::kFullScaleMv;
    const uint32_t clamped = std::min<uint32_t>(mv, fullScale);
    return static_cast<uint16_t>((clamped * kAxisMax + fullScale / 2u) / fullScale);
}

}  // namespace

JoystickOutputs OneToOneJoystick::map(const InputState& state) const {
    JoystickOutputs joystick;
    if (!state.ready) {
        return joystick;
    }

    const std::size_t modules = std::min<std::size_t>({numModules_, state.numModules, kMaxModules});
    for (std::size_t m = 0; m < modules; ++m) {
        const auto active = static_cast<uint8_t>(state.board[m] & ~claimed_[m]);
        for (std::size_t pin = 1; pin <= 8; ++pin) {
            if ((active >> (8 - pin)) & 1u) {
                press(joystick, m * 8 + pin);
            }
        }
    }

    const std::size_t firstRotaryButton = 8 * numModules_ + 1;
    for (std::size_t r = 0; r < std::min(numRotaries_, kNumRotaries); ++r) {
        const int8_t position = state.rotaryPos[r];
        if (position >= 0 && position < kRotaryPositions) {
            press(joystick, firstRotaryButton + r * kButtonsPerRotary + static_cast<std::size_t>(position));
        }
    }

    const std::size_t firstEncoderButton = firstRotaryButton + numRotaries_ * kButtonsPerRotary;
    const std::size_t encoders = std::min<std::size_t>({numEncoders_, state.numEncoders, kMaxEncoders});
    for (std::size_t e = 0; e < encoders; ++e) {
        // Two's complement: & 3 is the count modulo 4, also for negative counts and across the wrap.
        const std::size_t step = static_cast<uint16_t>(state.encoderCount[e]) & 3u;
        press(joystick, firstEncoderButton + e * kButtonsPerEncoder + step);
    }

    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        joystick.setAxis(axisAt(ch), analogAxis(state.analogMv[ch]));
    }
    return joystick;
}

Outputs OneToOneMap::map(const InputState& unitA, const InputState& unitB) const {
    Outputs outputs;
    outputs.joystick(Joystick::A) = unitA_.map(unitA);
    outputs.joystick(Joystick::B) = unitB_.map(unitB);
    return outputs;
}
