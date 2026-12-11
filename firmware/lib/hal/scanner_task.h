#pragma once

#include <cstdint>
#include <optional>

#include <freertos/FreeRTOS.h>

#include "mux_adc.h"
#include "raw_chain.h"
#include "scan_loop.h"
#include "scanner_snapshot.h"
#include "shift_chain.h"
#include "wiring_types.h"

// The scanner on core 1: owns the shift chain and the mux/ADC, runs ScanLoop in a busy loop, and
// hands each snapshot to core 0 under a spinlock. AUX0 toggles every tick. docs/scanner.md.
class ScannerTask {
public:
    explicit ScannerTask(const ScannerWiring& wiring);

    // Sets up the pins and the ADC, then starts the task. Call once from setup().
    void begin();

    // A copy of the latest snapshot; sequence 0 until the first publish. Safe from core 0.
    ScannerSnapshot snapshot() const;

    // Set in begin(), before the task starts; constant afterwards.
    bool started() const { return started_; }
    bool adcCalibrated() const { return mux_.calibrated(); }
    uint32_t chainSetupErrors() const { return chain_.setupErrorCount(); }
    uint32_t adcSetupErrors() const { return mux_.setupErrorCount(); }
    uint32_t probeSetupErrors() const { return setupErrors_; }

private:
    // ScanHardware for the ESP32 (scan_loop.h).
    class Hardware {
    public:
        Hardware(ShiftChain& chain, MuxAdc& mux) : chain_(chain), mux_(mux) {}

        Micros now() const;
        void tickStarted();
        RawChain readChain() { return chain_.read(); }
        std::optional<uint16_t> convert() { return mux_.convert(); }
        std::optional<uint16_t> toMillivolts(uint16_t raw) const { return mux_.toMillivolts(raw); }
        void setChannel(MuxChannel channel) { mux_.setChannel(channel); }

    private:
        ShiftChain& chain_;
        MuxAdc& mux_;
        bool probeHigh_ = false;
    };

    static void run(void* self);
    [[noreturn]] void loop();

    ShiftChain chain_;
    MuxAdc mux_;
    Hardware hardware_;
    ScanLoop<Hardware> scanLoop_;
    mutable portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
    ScannerSnapshot published_;
    bool started_ = false;
    uint32_t setupErrors_ = 0;
};
