#pragma once

#include <cstdint>

// What the LED has to show, rebuilt by the caller on every pass.
struct LedStatus {
    bool scannerStalled = false;
};

// The on-module RGB LED. Patterns and their meanings: docs/status_led.md.
class StatusLed {
public:
    void begin();
    void update(const LedStatus& status);

private:
    enum class Colour : uint8_t { Off, Red, Green, Blue };

    Colour colourNow(const LedStatus& status) const;
    static void write(Colour colour);

    int64_t beginUs_ = 0;
    Colour shown_ = Colour::Off;
};
