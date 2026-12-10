// Unit A: connected to the PC over USB, does HID and mapping. FIRMWARE_PLAN.md §7.

#include <Arduino.h>
#include <esp_timer.h>

#include "analog_command.h"
#include "console.h"
#include "hid_test_command.h"
#include "mux_adc.h"
#include "raw_command.h"
#include "shift_chain.h"
#include "status_led.h"
#include "usb_console.h"
#include "usb_hid.h"
// Including the wiring tables runs their compile-time checks.
#include "wiring_a.h"
#include "wiring_b.h"

namespace {

StatusLed statusLed;
Console console{"A", usbConsolePortOpen};
ShiftChain chain{wiring_a::kScanner.numModules};
RawCommand rawCommand{chain};
MuxAdc mux;
AnalogCommand analogCommand{mux};
UsbHid usbHid;
// The only source of HID outputs until a mode maps the inputs.
HidTestCommand hidTest{usbHid};

}  // namespace

void setup() {
    statusLed.begin();
    console.begin();
    chain.begin();
    rawCommand.begin(console);
    mux.begin();
    analogCommand.begin(console);
    hidTest.begin(console);
}

void loop() {
    console.poll();
    usbHid.poll(hidTest.outputs(), Micros{esp_timer_get_time()});
    statusLed.update();
    delay(1);
}
