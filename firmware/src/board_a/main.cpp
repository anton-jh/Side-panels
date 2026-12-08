// Unit A: connected to the PC over USB, does HID and mapping. FIRMWARE_PLAN.md §7.

#include <Arduino.h>

#include "console.h"
#include "status_led.h"
// Including the wiring tables runs their compile-time checks.
#include "wiring_a.h"
#include "wiring_b.h"

namespace {

StatusLed statusLed;
Console console{"A"};

}  // namespace

void setup() {
    statusLed.begin();
    console.begin();
}

void loop() {
    console.poll();
    statusLed.update();
    delay(1);
}
