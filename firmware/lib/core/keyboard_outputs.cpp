#include "keyboard_outputs.h"

void KeyboardOutputs::set(Key key, bool down) {
    const auto mask = static_cast<uint8_t>(1u << (key.usage() % 8));
    uint8_t& byte = down_[key.usage() / 8];
    byte = static_cast<uint8_t>(down ? (byte | mask) : (byte & ~mask));
}

bool KeyboardOutputs::isDown(Key key) const {
    return (down_[key.usage() / 8] >> (key.usage() % 8) & 1u) != 0;
}
