#include "status_led.h"

#include <Arduino.h>
#include <esp_timer.h>

#include "hw_pins.h"

namespace {

constexpr uint8_t kBrightness = 40;  // of 255; full brightness is glaring up close
constexpr int64_t kSelfTestStepUs = 200'000;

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
    return status.scannerStalled ? Colour::Red : Colour::Off;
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
    }
    rgbLedWrite(pins::kStatusLed, r, g, b);
}
