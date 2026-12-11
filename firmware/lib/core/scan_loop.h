#pragma once

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <optional>

#include "input_processor.h"
#include "raw_chain.h"
#include "scan_schedule.h"
#include "scan_time.h"
#include "scanner_snapshot.h"
#include "wiring_types.h"

// What the scan loop needs from the board. The ESP32 version is in lib/hal/scanner_task.*; tests
// use a fake. now() is the only clock the loop sees.
template <typename T>
concept ScanHardware = requires(T hw, MuxChannel channel, uint16_t raw) {
    { hw.now() } -> std::same_as<Micros>;
    { hw.tickStarted() };
    { hw.readChain() } -> std::same_as<RawChain>;
    { hw.convert() } -> std::same_as<std::optional<uint16_t>>;
    { hw.toMillivolts(raw) } -> std::same_as<std::optional<uint16_t>>;
    { hw.setChannel(channel) };
};

struct ScanLoopConfig {
    ScanTiming timing{};
    InputProcessorConfig processor{};
    uint8_t ticksPerPublish = 5;  // 1 kHz at the default 5 kHz tick
};

// One scanner tick at a time (docs/scanner.md): read the chain, run one ADC conversion, and on the
// last tick of a slot average the slot's conversions and switch the mux. Publishes a snapshot every
// ticksPerPublish ticks. Busy-polled on core 1; does nothing between ticks.
template <ScanHardware Hardware>
class ScanLoop {
public:
    ScanLoop(Hardware& hardware, const ScannerWiring& wiring, ScanLoopConfig config = {})
        : hardware_(hardware),
          schedule_(config.timing),
          processor_(wiring, config.processor),
          ticksPerPublish_(std::max<uint8_t>(config.ticksPerPublish, 1)) {
        snapshot_.chain = RawChain{wiring.numModules};
    }

    // Sets the mux for the first slot. Call once before the first poll().
    void begin() { hardware_.setChannel(ScanSchedule::firstChannel()); }

    // Runs a tick if one is due. True when it published a new snapshot().
    bool poll() {
        const Micros start = hardware_.now();
        const std::optional<ScanTick> tick = schedule_.poll(start);
        if (!tick) {
            return false;
        }
        hardware_.tickStarted();
        ScannerStats& stats = snapshot_.stats;
        if (stats.ticks == 0) {
            stats.firstTickAt = start;
        }
        ++stats.ticks;

        const RawChain chain = hardware_.readChain();
        processor_.onChainRead(chain.moduleBytes(), *tick, start);
        if (!chain.tailOk()) {
            ++stats.tailErrors;
        }

        if (const std::optional<uint16_t> raw = hardware_.convert()) {
            adcSum_ += *raw;
            ++adcCount_;
        } else {
            ++stats.adcErrors;
        }
        if (tick->lastInSlot) {
            finishVisit(tick->channel, start);
            hardware_.setChannel(tick->next);
        }

        const bool publish = ++ticksSincePublish_ >= ticksPerPublish_;
        if (publish) {
            ticksSincePublish_ = 0;
            stats.overruns = schedule_.overruns();
            snapshot_.chain = chain;
            snapshot_.at = start;
            ++snapshot_.sequence;
            processor_.fill(snapshot_.state, start);
            snapshot_.state.diagnostics.scanOverruns = static_cast<uint16_t>(stats.overruns);
        }

        const auto busyUs = static_cast<uint32_t>((hardware_.now() - start).count());
        stats.longestTickUs = std::max(stats.longestTickUs, busyUs);
        trackRecentLongest(start, busyUs);
        return publish;
    }

    const ScannerSnapshot& snapshot() const { return snapshot_; }

private:
    static constexpr Micros kRecentWindow = std::chrono::seconds{1};

    // Windows start at the first tick and follow on from each other, each closed by the first
    // tick that starts a whole window after it opened.
    void trackRecentLongest(Micros start, uint32_t busyUs) {
        if (snapshot_.stats.ticks == 1) {
            windowStart_ = start;
        } else if (start - windowStart_ >= kRecentWindow) {
            snapshot_.stats.recentLongestTickUs = windowLongestUs_;
            windowLongestUs_ = 0;
            windowStart_ = start;
        }
        windowLongestUs_ = std::max(windowLongestUs_, busyUs);
    }

    // A visit with no successful conversion is dropped: its errors are already counted.
    void finishVisit(MuxChannel channel, Micros now) {
        if (adcCount_ > 0) {
            const auto average = static_cast<uint16_t>((adcSum_ + adcCount_ / 2) / adcCount_);
            if (const std::optional<uint16_t> mv = hardware_.toMillivolts(average)) {
                processor_.onAnalog(channel, *mv, now);
                snapshot_.visitMv[channel.value] = *mv;
                ++snapshot_.visits[channel.value];
            } else {
                ++snapshot_.stats.adcErrors;
            }
        }
        adcSum_ = 0;
        adcCount_ = 0;
    }

    Hardware& hardware_;
    ScanSchedule schedule_;
    InputProcessor processor_;
    uint8_t ticksPerPublish_;
    uint8_t ticksSincePublish_ = 0;
    uint32_t adcSum_ = 0;
    uint32_t adcCount_ = 0;
    Micros windowStart_{};
    uint32_t windowLongestUs_ = 0;
    ScannerSnapshot snapshot_;
};
