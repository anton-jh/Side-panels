// Unit A: connected to the PC over USB, does HID and mapping. FIRMWARE_PLAN.md §7.

#include <Arduino.h>
#include <esp_timer.h>

#include "analog_command.h"
#include "build_info.h"
#include "console.h"
#include "heartbeat_sender.h"
#include "hid_test_command.h"
#include "inputs_command.h"
#include "link_command.h"
#include "link_uart.h"
#include "link_view.h"
#include "one_to_one_map.h"
#include "raw_command.h"
#include "remote_input.h"
#include "scanner_task.h"
#include "scanner_watchdog.h"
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
ScannerWatchdog scannerWatchdog;
LinkUart linkUart;
RemoteInput unitB{{.wiringHash = wiringHash(wiring_b::kScanner), .buildId = build_info::buildId()}};
HeartbeatSender heartbeatSender;
UnitBLinkView unitBLinkView{unitB};
RawCommand rawCommand{scanner};
AnalogCommand analogCommand{scanner};
InputsCommand inputsCommand{scanner, scannerWatchdog, wiring_a::kScanner, &unitB, wiring_b::kScanner};
LinkCommand linkCommand{linkUart, unitBLinkView};
UsbHid usbHid;
HidTestCommand hidTest{usbHid};
static_assert(fitsOneToOne(wiring_a::kScanner));
static_assert(fitsOneToOne(wiring_b::kScanner));
constexpr OneToOneMap oneToOne{wiring_a::kScanner, wiring_b::kScanner};

LinkLed linkLed(Micros now) {
    if (!unitB.present(now)) {
        return LinkLed::PeerAbsent;
    }
    return unitB.wiringMismatch(now) || unitB.buildMismatch(now) ? LinkLed::PeerMismatch : LinkLed::Ok;
}

}  // namespace

void setup() {
    statusLed.begin();
    console.begin();
    scanner.begin();
    linkUart.begin();
    rawCommand.begin(console);
    analogCommand.begin(console);
    inputsCommand.begin(console);
    linkCommand.begin(console);
    hidTest.begin(console);
}

void loop() {
    console.poll();
    const ScannerSnapshot snapshot = scanner.snapshot();
    const Micros now{esp_timer_get_time()};
    linkUart.poll(now, [now](const Frame& frame) { unitB.onStateFrame(frame, now); });
    // Heartbeats go out even while the scanner is stalled: they only say that unit A is running.
    if (const auto heartbeat = heartbeatSender.poll(Heartbeat{build_info::buildId()}, now)) {
        linkUart.send(*heartbeat);
    }

    // A stalled scanner's last state is stale: report neutral inputs instead (docs/scanner.md).
    const bool scannerLive = scannerWatchdog.update(snapshot.sequence, now);
    const InputState local = scannerLive ? snapshot.state : InputState{};
    // Unit B absent or not ready yet: its inputs are neutral, never stale (docs/link.md).
    const InputState remote = unitB.current(now).value_or(InputState{});
    usbHid.poll(hidTest.select(oneToOne.map(local, remote)), now);
    statusLed.update(LedStatus{.scannerStalled = !scannerLive, .link = linkLed(now)});
    delay(1);
}
