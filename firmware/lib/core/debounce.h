#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "scan_time.h"

// Defaults from FIRMWARE_PLAN.md §5.1; docs/debounce.md.
struct DebounceTiming {
    Micros confirm = std::chrono::microseconds{300};  // a change must hold this long (~3 samples)
    Micros lockout = std::chrono::milliseconds{8};    // then the bit is frozen while contacts bounce
};

// "Confirm, then lock out" debouncing of a group of bits, one byte per module in chain order.
// Input and output are logical levels (1 = active). The first update is taken as the stable
// state as it is, without edges.
template <std::size_t NumBytes>
class DebounceBank {
public:
    static_assert(NumBytes > 0);

    explicit DebounceBank(DebounceTiming timing = {}) : timing_(timing) {}

    void update(std::span<const uint8_t, NumBytes> logical, Micros now) {
        if (!seeded_) {
            for (std::size_t i = 0; i < NumBytes; ++i) {
                stable_[i] = logical[i];
            }
            seeded_ = true;
            return;
        }
        for (std::size_t byte = 0; byte < NumBytes; ++byte) {
            const auto differing = static_cast<uint8_t>(logical[byte] ^ stable_[byte]);
            const auto needsWork = static_cast<uint8_t>(differing | pending_[byte]);
            if (needsWork == 0) {
                continue;  // the usual case: nothing changed and nothing is waiting
            }
            for (std::size_t bit = 0; bit < 8; ++bit) {
                if (((needsWork >> bit) & 1u) != 0) {
                    updateBit(byte, bit, ((differing >> bit) & 1u) != 0, now);
                }
            }
        }
    }

    const std::array<uint8_t, NumBytes>& stable() const { return stable_; }

private:
    void updateBit(std::size_t byte, std::size_t bit, bool differs, Micros now) {
        const auto mask = static_cast<uint8_t>(1u << bit);
        if (!differs) {
            pending_[byte] &= static_cast<uint8_t>(~mask);
            return;
        }
        const std::size_t index = byte * 8 + bit;
        if ((pending_[byte] & mask) == 0) {
            pending_[byte] |= mask;
            differSince_[index] = now;
        }
        if (now < lockedUntil_[index] || now - differSince_[index] < timing_.confirm) {
            return;
        }
        stable_[byte] ^= mask;
        pending_[byte] &= static_cast<uint8_t>(~mask);
        lockedUntil_[index] = now + timing_.lockout;
    }

    DebounceTiming timing_;
    bool seeded_ = false;
    std::array<uint8_t, NumBytes> stable_{};
    std::array<uint8_t, NumBytes> pending_{};  // bits that differed from stable_ in the last update
    std::array<Micros, NumBytes * 8> differSince_{};
    std::array<Micros, NumBytes * 8> lockedUntil_{};
};
