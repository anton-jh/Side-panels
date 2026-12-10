#include "analog_view.h"

#include <cinttypes>
#include <cmath>

namespace {

unsigned j5Pin(std::size_t channel) {
    return static_cast<unsigned>(8 - channel);
}

// Rounded to tenths, as an integer: printf of a float would promote it to double.
unsigned tenths(float value) {
    return static_cast<unsigned>(std::lround(value * 10.0f));
}

}  // namespace

void printAnalogReadings(const std::array<uint16_t, kNumAnalog>& millivolts, TextOut& out) {
    out.print("ch  j5  mv\n");
    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        out.printf("%-3u %-3u %u\n", static_cast<unsigned>(ch), j5Pin(ch), millivolts[ch]);
    }
}

void printAnalogStats(const std::array<AnalogStats, kNumAnalog>& stats, TextOut& out) {
    out.print("ch  j5  mean  min   max   pp    sd     n\n");
    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        const AnalogStats& s = stats[ch];
        const unsigned sd = tenths(s.stddev());
        out.printf("%-3u %-3u %-5ld %-5u %-5u %-5u %3u.%u  %" PRIu32 "\n", static_cast<unsigned>(ch), j5Pin(ch),
                   std::lround(s.mean()), s.min(), s.max(), s.peakToPeak(), sd / 10, sd % 10, s.count());
    }
}
