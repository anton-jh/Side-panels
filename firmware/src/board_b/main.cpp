// Unit B: scans its inputs and sends its state to unit A over the link. FIRMWARE_PLAN.md §8.

#include <Arduino.h>
#include <esp_random.h>
#include <esp_timer.h>

#include "analog_command.h"
#include "build_info.h"
#include "console.h"
#include "heartbeat_monitor.h"
#include "inputs_command.h"
#include "link_command.h"
#include "link_uart.h"
#include "link_view.h"
#include "raw_command.h"
#include "scanner_task.h"
#include "scanner_watchdog.h"
#include "state_sender.h"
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
LinkUart linkUart;
HeartbeatMonitor unitA{build_info::buildId()};
StateSender stateSender;
UnitALinkView unitALinkView{unitA, stateSender};
RawCommand rawCommand{scanner};
AnalogCommand analogCommand{scanner};
InputsCommand inputsCommand{scanner, scannerWatchdog, wiring_b::kScanner};
LinkCommand linkCommand{linkUart, unitALinkView};

// Random per boot, so unit A can tell a reboot from a pause (docs/link.md). Without RF the value may
// repeat across boots; a reboot also shows as an absence of far more than 50 ms.
uint32_t bootId = 0;

// The fields the scanner doesn't fill: who this unit is, and the link's receiving errors.
InputState stateToSend(const InputState& scanned) {
    InputState state = scanned;
    state.bootId = bootId;
    state.buildId = build_info::buildId();
    state.diagnostics.linkRxErrors = static_cast<uint16_t>(linkUart.rxErrors() + unitA.invalidHeartbeats());
    return state;
}

LinkLed linkLed(Micros now) {
    if (!unitA.present(now)) {
        return LinkLed::PeerAbsent;
    }
    return unitA.buildMismatch(now) ? LinkLed::PeerMismatch : LinkLed::Ok;
}

}  // namespace

void setup() {
    bootId = esp_random();
    statusLed.begin();
    console.begin();
    scanner.begin();
    linkUart.begin();
    rawCommand.begin(console);
    analogCommand.begin(console);
    inputsCommand.begin(console);
    linkCommand.begin(console);
}

void loop() {
    console.poll();
    const ScannerSnapshot snapshot = scanner.snapshot();
    const Micros now{esp_timer_get_time()};
    linkUart.poll(now, [now](const Frame& frame) { unitA.onFrame(frame, now); });

    // Nothing is sent before the first snapshot or while the scanner is stalled, so unit A sees
    // unit B as absent and keeps its inputs neutral (FIRMWARE_PLAN.md §9). Unit B never waits for A.
    const bool scannerLive = scannerWatchdog.update(snapshot.sequence, now);
    if (scannerLive && snapshot.sequence != 0) {
        if (const auto frame = stateSender.poll(stateToSend(snapshot.state), now)) {
            linkUart.send(*frame);
        }
    }
    statusLed.update(LedStatus{.scannerStalled = !scannerLive, .link = linkLed(now)});
    delay(1);
}
