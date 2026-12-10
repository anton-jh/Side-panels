// Unit B: scans its inputs and sends its state to unit A over the link. FIRMWARE_PLAN.md §8.

#include <Arduino.h>

#include "analog_command.h"
#include "console.h"
#include "mux_adc.h"
#include "raw_command.h"
#include "shift_chain.h"
#include "status_led.h"
// Including the wiring tables runs their compile-time checks.
#include "wiring_b.h"

namespace {

// The chip's USB serial/JTAG port: true while USB is plugged in and the PC is reading the port.
bool consolePortOpen() {
    return static_cast<bool>(Serial);
}

StatusLed statusLed;
Console console{"B", consolePortOpen};
ShiftChain chain{wiring_b::kScanner.numModules};
RawCommand rawCommand{chain};
MuxAdc mux;
AnalogCommand analogCommand{mux};

}  // namespace

void setup() {
    statusLed.begin();
    console.begin();
    chain.begin();
    rawCommand.begin(console);
    mux.begin();
    analogCommand.begin(console);
}

void loop() {
    console.poll();
    statusLed.update();
    delay(1);
}
