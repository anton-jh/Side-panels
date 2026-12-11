#pragma once

#include <cstdint>

// What the LED shows about the link; each unit picks one in its main.cpp (docs/status_led.md).
enum class LinkLed : uint8_t {
    Ok,            // steady green: the other unit is there and runs the same firmware
    PeerAbsent,    // amber blink: the other unit is absent
    PeerMismatch,  // magenta blink: the other unit runs another build (or, on unit A, other wiring)
};

// What the LED has to show, rebuilt by the caller on every pass.
struct LedStatus {
    bool scannerStalled = false;
    LinkLed link = LinkLed::PeerAbsent;  // nothing heard from the other unit yet
};

// The on-module RGB LED. Patterns and their meanings: docs/status_led.md.
class StatusLed {
public:
    void begin();
    void update(const LedStatus& status);

private:
    enum class Colour : uint8_t { Off, Red, Green, Blue, Amber, Magenta };

    Colour colourNow(const LedStatus& status) const;
    static void write(Colour colour);

    int64_t beginUs_ = 0;
    Colour shown_ = Colour::Off;
};
