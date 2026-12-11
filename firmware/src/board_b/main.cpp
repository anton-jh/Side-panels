// Unit B: scans its inputs and sends its state to unit A over the link. FIRMWARE_PLAN.md §8.

#include <Arduino.h>
#include <esp_timer.h>

#include "analog_command.h"
#include "console.h"
#include "inputs_command.h"
#include "raw_command.h"
#include "scanner_task.h"
#include "scanner_watchdog.h"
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
ScannerTask scanner{wiring_b::kScanner};
ScannerWatchdog scannerWatchdog;
RawCommand rawCommand{scanner};
AnalogCommand analogCommand{scanner};
InputsCommand inputsCommand{scanner, scannerWatchdog, wiring_b::kScanner};

}  // namespace

void setup() {
    statusLed.begin();
    console.begin();
    scanner.begin();
    rawCommand.begin(console);
    analogCommand.begin(console);
    inputsCommand.begin(console);
}

void loop() {
    console.poll();
    const bool scannerLive = scannerWatchdog.update(scanner.snapshot().sequence, Micros{esp_timer_get_time()});
    statusLed.update(LedStatus{.scannerStalled = !scannerLive});
    delay(1);
}
