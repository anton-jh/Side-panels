#pragma once

#include <cstdint>

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_oneshot.h>

#include "scan_schedule.h"

// The 74HC4051 address lines and the ADC on its common output (GPIO7, ADC1 channel 6).
// AUX1 is high during each channel's conversions, for a logic analyzer. docs/analog.md.
class MuxAdc {
public:
    void begin();

    // Also switches the rotary phase: ADDR2 drives the rotary transistors (FIRMWARE_PLAN.md §1.5).
    void setChannel(MuxChannel channel);

    // One mux visit: 1 conversion discarded, 4 averaged, converted to mV (FIRMWARE_PLAN.md §5.5).
    // Failed conversions are left out and counted; 0 if all of them failed.
    uint16_t readMillivolts();

    // false: the chip's ADC calibration couldn't be set up, and mV are a linear estimate.
    bool calibrated() const { return cali_ != nullptr; }

    // Driver calls in begin() that failed. Should be 0.
    uint32_t setupErrorCount() const { return setupErrors_; }
    // Conversions or mV conversions that failed. Should be 0.
    uint32_t readErrorCount() const { return readErrors_; }

private:
    uint16_t toMillivolts(int raw);

    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_channel_t channel_{};
    adc_cali_handle_t cali_ = nullptr;
    uint32_t setupErrors_ = 0;
    uint32_t readErrors_ = 0;
};
