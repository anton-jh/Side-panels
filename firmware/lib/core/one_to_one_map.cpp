#include "one_to_one_map.h"

#include <algorithm>
#include <optional>

namespace {

static_assert(kMaxModules * 8 <= JoyButton::kCount);
static_assert(kNumRotaries * kRotaryPositions <= JoyButton::kCount);
static_assert(kNumAnalog == kNumJoyAxes);
static_assert(((kAxisMax + 1u) & kAxisMax) == 0, "encoder axes wrap with a mask");

constexpr JoyAxis axisAt(std::size_t index) { return static_cast<JoyAxis>(index); }

void press(JoystickOutputs& joystick, std::size_t number) {
    if (const std::optional<JoyButton> button = JoyButton::fromNumber(static_cast<int>(number))) {
        joystick.setButton(*button, true);
    }
}

uint16_t analogAxis(uint16_t mv) {
    const uint32_t clamped = std::min(mv, OneToOneMap::kFullScaleMv);
    return static_cast<uint16_t>((clamped * kAxisMax + OneToOneMap::kFullScaleMv / 2u) / OneToOneMap::kFullScaleMv);
}

uint16_t encoderAxis(int16_t count) {
    const auto offset = static_cast<uint32_t>(static_cast<int32_t>(count) * OneToOneMap::kAxisPerClick);
    return static_cast<uint16_t>((kAxisCentre + offset) & kAxisMax);
}

}  // namespace

Outputs OneToOneMap::map(const InputState& state) const {
    Outputs outputs;
    if (!state.ready) {
        return outputs;
    }

    JoystickOutputs& ja = outputs.joystick(Joystick::A);
    for (std::size_t m = 0; m < state.numModules && m < kMaxModules; ++m) {
        const auto active = static_cast<uint8_t>(state.board[m] & ~claimed_[m]);
        for (std::size_t pin = 1; pin <= 8; ++pin) {
            if ((active >> (8 - pin)) & 1u) {
                press(ja, m * 8 + pin);
            }
        }
    }
    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        ja.setAxis(axisAt(ch), analogAxis(state.analogMv[ch]));
    }

    JoystickOutputs& jb = outputs.joystick(Joystick::B);
    for (std::size_t r = 0; r < kNumRotaries; ++r) {
        const int8_t position = state.rotaryPos[r];
        if (position >= 0 && position < kRotaryPositions) {
            press(jb, r * kRotaryPositions + static_cast<std::size_t>(position) + 1);
        }
    }
    const std::size_t encoders = std::min<std::size_t>(state.numEncoders, kMaxEncoders);
    for (std::size_t e = 0; e < encoders; ++e) {
        jb.setAxis(axisAt(e), encoderAxis(state.encoderCount[e]));
    }
    return outputs;
}
