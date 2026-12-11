#pragma once

#include <array>
#include <cstdint>

#include "input_state.h"
#include "raw_chain.h"
#include "scan_time.h"

// Scanner counters since boot (docs/scanner.md).
struct ScannerStats {
    Micros firstTickAt{};
    uint32_t ticks = 0;
    uint32_t overruns = 0;
    uint32_t tailErrors = 0;     // chain reads whose tail bytes weren't 0xFF
    uint32_t adcErrors = 0;      // failed conversions or mV conversions
    uint32_t longestTickUs = 0;  // the longest tick's work, from its start to the end of publishing
    uint32_t recentLongestTickUs = 0;  // the same, over the last whole second (0 until one has passed)
};

// What the scanner publishes to core 0, every 0.8 ms (the first tick of each slot): the unit's InputState plus
// the raw readings and counters the console shows.
struct ScannerSnapshot {
    uint32_t sequence = 0;  // publishes since boot; 0 = nothing published yet
    Micros at{};            // time of the tick that published it
    InputState state{};
    RawChain chain{0};                          // the last chain read
    std::array<uint16_t, kNumAnalog> visitMv{};  // each channel's last visit, averaged, in mV
    std::array<uint32_t, kNumAnalog> visits{};   // visits per channel since boot
    ScannerStats stats{};
};
