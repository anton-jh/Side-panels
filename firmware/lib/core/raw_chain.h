#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "input_state.h"

// Bytes clocked past the last module on every read. The last module's DS is tied high, so they
// read 0xFF unless the chain is shorter than the wiring table says or broken (FIRMWARE_PLAN.md §1.3).
inline constexpr std::size_t kChainTailBytes = 2;
inline constexpr std::size_t kMaxChainBytes = kMaxModules + kChainTailBytes;
inline constexpr uint8_t kChainTailValue = 0xFF;

// One read of the shift-register chain, raw levels (1 = high = inactive): one byte per module in
// chain order, then kChainTailBytes. Bit 7 = J1 pin 1, bit 0 = J1 pin 8 (FIRMWARE_PLAN.md §1.2).
class RawChain {
public:
    explicit RawChain(std::size_t numModules) : numModules_(numModules < kMaxModules ? numModules : kMaxModules) {}

    std::size_t numModules() const { return numModules_; }
    std::size_t numBytes() const { return numModules_ + kChainTailBytes; }

    uint8_t byte(std::size_t index) const { return bytes_[index]; }
    void setByte(std::size_t index, uint8_t value) { bytes_[index] = value; }

    // The module bytes, without the tail.
    std::span<const uint8_t> moduleBytes() const { return {bytes_.data(), numModules_}; }

    // pin = J1 pin 1..8.
    bool level(std::size_t index, int pin) const { return (bytes_[index] >> (8 - pin)) & 1u; }

    bool isTail(std::size_t index) const { return index >= numModules_; }
    bool tailOk() const;

    bool operator==(const RawChain&) const = default;

private:
    std::size_t numModules_;
    std::array<uint8_t, kMaxChainBytes> bytes_{};
};
