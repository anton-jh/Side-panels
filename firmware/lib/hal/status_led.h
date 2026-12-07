#pragma once

#include <cstdint>

// The on-module RGB LED. Patterns and their meanings: docs/status_led.md.
class StatusLed {
public:
    void begin();
    void update();

private:
    enum class Colour : uint8_t { Off, Red, Green, Blue };

    Colour colourNow() const;
    static void write(Colour colour);

    int64_t beginUs_ = 0;
    Colour shown_ = Colour::Off;
};
