#pragma once

#include <array>
#include <cstdint>

#include "analog_stats.h"
#include "input_state.h"
#include "text_out.h"

// Console views of the 74HC4051 channels (docs/analog.md). Rows are in channel order, each with
// its J5 terminal: channel n is J5 pin 8 - n (FIRMWARE_PLAN.md §1.4).

// One reading per channel: "ch  j5  mv".
void printAnalogReadings(const std::array<uint16_t, kNumAnalog>& millivolts, TextOut& out);

// Noise per channel over a window: mean, min, max, peak-to-peak, standard deviation (mV, one
// decimal) and the number of readings.
void printAnalogStats(const std::array<AnalogStats, kNumAnalog>& stats, TextOut& out);
