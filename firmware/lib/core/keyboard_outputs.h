#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// The keys held down on the HID keyboard (FIRMWARE_PLAN.md §7.6, docs/usb_hid.md).

// Not constexpr: reaching it while evaluating a consteval function is a compile error.
void keyUsageOutOfRange();

// A key as its HID usage (Keyboard/Keypad page): 0x04 (A) .. 0xE7 (right GUI). 0xE0..0xE7 are
// the modifiers. Key{0x02} doesn't compile; runtime values (console) go through fromUsage().
class Key {
public:
    static constexpr uint8_t kFirst = 0x04;
    static constexpr uint8_t kFirstModifier = 0xE0;
    static constexpr uint8_t kLast = 0xE7;

    consteval explicit Key(int usage) : usage_(static_cast<uint8_t>(usage)) {
        if (usage < kFirst || usage > kLast) {
            keyUsageOutOfRange();
        }
    }

    static constexpr std::optional<Key> fromUsage(int usage) {
        if (usage < kFirst || usage > kLast) {
            return std::nullopt;
        }
        return Key(Checked{}, static_cast<uint8_t>(usage));
    }

    constexpr uint8_t usage() const { return usage_; }
    constexpr bool isModifier() const { return usage_ >= kFirstModifier; }

    constexpr bool operator==(const Key&) const = default;

private:
    struct Checked {};
    constexpr Key(Checked, uint8_t usage) : usage_(usage) {}

    uint8_t usage_;
};

class KeyboardOutputs {
public:
    static constexpr std::size_t kBitmapBytes = 256 / 8;

    void set(Key key, bool down);
    bool isDown(Key key) const;

    // Usage u is bit u % 8 of byte u / 8. Only usages a Key can hold are ever set.
    const std::array<uint8_t, kBitmapBytes>& bitmap() const { return down_; }

    bool operator==(const KeyboardOutputs&) const = default;

private:
    std::array<uint8_t, kBitmapBytes> down_{};
};
