// Unit A: connected to the PC over USB, does HID and mapping. FIRMWARE_PLAN.md §7.

#include <Arduino.h>
#include <esp_timer.h>

#include "analog_command.h"
#include "console.h"
#include "hid_test_command.h"
#include "inputs_command.h"
#include "one_to_one_map.h"
#include "raw_command.h"
#include "scanner_task.h"
#include "status_led.h"
#include "usb_console.h"
#include "usb_hid.h"
// Including the wiring tables runs their compile-time checks.
#include "wiring_a.h"
#include "wiring_b.h"

namespace {

StatusLed statusLed;
Console console{"A", usbConsolePortOpen};
ScannerTask scanner{wiring_a::kScanner};
RawCommand rawCommand{scanner};
AnalogCommand analogCommand{scanner};
InputsCommand inputsCommand{scanner, wiring_a::kScanner};
UsbHid usbHid;
HidTestCommand hidTest{usbHid};
static_assert(fitsOneToOne(wiring_a::kScanner));
constexpr OneToOneMap oneToOne{wiring_a::kScanner};

}  // namespace

void setup() {
    statusLed.begin();
    console.begin();
    scanner.begin();
    rawCommand.begin(console);
    analogCommand.begin(console);
    inputsCommand.begin(console);
    hidTest.begin(console);
}

void loop() {
    console.poll();
    const Outputs mapped = oneToOne.map(scanner.snapshot().state);
    usbHid.poll(hidTest.select(mapped), Micros{esp_timer_get_time()});
    statusLed.update();
    delay(1);
}
