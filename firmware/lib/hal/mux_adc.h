#pragma once

#include <cstdint>
#include <optional>

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_oneshot.h>

#include "scan_schedule.h"

// The 74HC4051 address lines and the ADC on its common output (GPIO7, ADC1 channel 6).
// AUX1 is high during each conversion, for a logic analyzer. docs/analog.md.
// After begin(), used only by the scanner task.
class MuxAdc {
public:
    void begin();

    // Also switches the rotary phase: ADDR2 drives the rotary transistors (FIRMWARE_PLAN.md §1.5).
    void setChannel(MuxChannel channel);

    // One conversion, 0..4095, about 46 µs. Nothing if it failed.
    std::optional<uint16_t> convert();

    // Calibrated, or a linear estimate when calibration couldn't be set up. Nothing if the
    // calibration call failed.
    std::optional<uint16_t> toMillivolts(uint16_t raw) const;

    // false: the chip's ADC calibration couldn't be set up, and mV are a linear estimate.
    bool calibrated() const { return cali_ != nullptr; }

    // Driver calls in begin() that failed. Should be 0.
    uint32_t setupErrorCount() const { return setupErrors_; }

private:
    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_channel_t channel_{};
    adc_cali_handle_t cali_ = nullptr;
    uint32_t setupErrors_ = 0;
};
