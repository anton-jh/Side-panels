#include "status_led.h"

#include <Arduino.h>
#include <esp_timer.h>

#include "hw_pins.h"

namespace {

constexpr uint8_t kBrightness = 40;  // of 255; full brightness is glaring up close
constexpr int64_t kSelfTestStepUs = 200'000;
constexpr int64_t kAbsentBlinkUs = 500'000;    // amber, 500 ms on / 500 ms off
constexpr int64_t kMismatchBlinkUs = 250'000;  // magenta, 250 ms on / 250 ms off

// On for the first half of each 2 x halfPeriodUs.
bool blinkOn(int64_t elapsedUs, int64_t halfPeriodUs) {
    return (elapsedUs / halfPeriodUs) % 2 == 0;
}

}  // namespace

void StatusLed::begin() {
    beginUs_ = esp_timer_get_time();
    shown_ = Colour::Off;
    write(shown_);
    update(LedStatus{});
}

void StatusLed::update(const LedStatus& status) {
    const Colour colour = colourNow(status);
    if (colour != shown_) {
        shown_ = colour;
        write(colour);
    }
}

StatusLed::Colour StatusLed::colourNow(const LedStatus& status) const {
    // Boot self-test: red, green, blue, then off.
    const int64_t elapsedUs = esp_timer_get_time() - beginUs_;
    if (elapsedUs < 1 * kSelfTestStepUs) {
        return Colour::Red;
    }
    if (elapsedUs < 2 * kSelfTestStepUs) {
        return Colour::Green;
    }
    if (elapsedUs < 3 * kSelfTestStepUs) {
        return Colour::Blue;
    }
    if (status.scannerStalled) {
        return Colour::Red;
    }
    switch (status.link) {
        case LinkLed::Ok: return Colour::Green;
        case LinkLed::PeerAbsent: return blinkOn(elapsedUs, kAbsentBlinkUs) ? Colour::Amber : Colour::Off;
        case LinkLed::PeerMismatch: return blinkOn(elapsedUs, kMismatchBlinkUs) ? Colour::Magenta : Colour::Off;
    }
    return Colour::Off;
}

void StatusLed::write(Colour colour) {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    switch (colour) {
        case Colour::Off: break;
        case Colour::Red: r = kBrightness; break;
        case Colour::Green: g = kBrightness; break;
        case Colour::Blue: b = kBrightness; break;
        case Colour::Amber:
            r = kBrightness;
            g = kBrightness * 2 / 5;
            break;
        case Colour::Magenta:
            r = kBrightness;
            b = kBrightness;
            break;
    }
    rgbLedWrite(pins::kStatusLed, r, g, b);
}
