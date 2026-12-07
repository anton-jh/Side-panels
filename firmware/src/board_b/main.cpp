// Unit B: scans its inputs and sends its state to unit A over the link. FIRMWARE_PLAN.md §8.

#include <Arduino.h>

#include "console.h"
#include "status_led.h"

namespace {

StatusLed statusLed;
Console console{"B"};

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
