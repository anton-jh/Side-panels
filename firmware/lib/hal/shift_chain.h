#pragma once

#include <cstddef>
#include <cstdint>

#include "raw_chain.h"

// Reads the 74HC165 chain by bit-banging PL, CP and Q7, plus kChainTailBytes past the last
// module. AUX2 is high during each read, for a logic analyzer. docs/shift_chain.md.
class ShiftChain {
public:
    explicit ShiftChain(std::size_t numModules) : numModules_(numModules) {}

    void begin();

    // Takes about 2 µs + 0.6 µs per bit (8 × (modules + 2) bits). Busy-waits; never yields.
    // After begin(), used only by the scanner task.
    RawChain read();

    // GPIO driver calls in begin() that failed. Should be 0.
    uint32_t setupErrorCount() const { return setupErrors_; }

private:
    std::size_t numModules_;
    uint32_t plLowCycles_ = 0;
    uint32_t settleCycles_ = 0;
    uint32_t minGapCycles_ = 0;
    uint32_t halfPeriodCycles_ = 0;
    uint32_t setupErrors_ = 0;
};
