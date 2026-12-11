#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "scan_time.h"

// Snapshots come every 0.8 ms (docs/scanner.md); 50 ms without one means the scanner stalled.
constexpr Micros kScannerStallTimeout = std::chrono::milliseconds{50};

// Whether the scanner on core 1 is still publishing, judged on core 0 from the snapshot sequence and
// core 0's own time. While it is stalled, the unit's inputs count as neutral (docs/scanner.md).
class ScannerWatchdog {
public:
    explicit ScannerWatchdog(Micros timeout = kScannerStallTimeout) : timeout_(timeout) {}

    // Call once per loop pass with the latest snapshot's sequence. True while the scanner is live: the
    // sequence changed within the timeout. The first call starts the clock, so a scanner that never
    // publishes counts as stalled one timeout later.
    bool update(uint32_t sequence, Micros now) {
        if (!lastChange_ || sequence != lastSequence_) {
            lastChange_ = now;
            lastSequence_ = sequence;
        }
        const bool stalled = now - *lastChange_ > timeout_;
        if (stalled && !stalled_) {
            ++stallCount_;
        }
        stalled_ = stalled;
        return !stalled;
    }

    bool stalled() const { return stalled_; }
    uint32_t stallCount() const { return stallCount_; }  // changes from live to stalled since boot

private:
    Micros timeout_;
    std::optional<Micros> lastChange_;
    uint32_t lastSequence_ = 0;
    bool stalled_ = false;
    uint32_t stallCount_ = 0;
};
