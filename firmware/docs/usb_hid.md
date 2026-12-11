# USB HID (unit A)

Unit A shows up on the PC as one USB device with two joysticks, a keyboard and the console's USB serial port (FIRMWARE_PLAN.md §7.6). The outputs come from the 1:1 test mapping of unit A's inputs (`docs/one_to_one.md`), or from manual outputs set with the console `hid` command (`docs/console.md`).

## USB identity

| Field | Value |
|---|---|
| VID:PID | `1209:0001` (pid.codes' range for private and test use) |
| Manufacturer | `anton-jh` |
| Product | `Side Panel` |
| Serial number | `1` |
| Device release (`bcdDevice`) | `0x0100` |

- Games store bindings per device. Change these only on purpose.
- The serial number is fixed, so Windows sees the same device on any USB port and after swapping the ESP32 module.
- Every interface string is also `Side Panel`. Windows names each HID device after its interface string, so both joysticks and the keyboard show up as `Side Panel`.
- Joysticks of one USB device can't get different names in DirectInput games: Windows uses one name per VID/PID. Games still keep them apart; press a button to see which is which.
- **After changing the report descriptor, raise `bcdDevice`**: Windows caches descriptors per VID/PID/release.

The core starts USB before `setup()` (`ARDUINO_USB_CDC_ON_BOOT`), so the identity can't be set with `USB.VID()` and friends. `src/board_a/usb_descriptors.cpp` replaces the core's weak TinyUSB descriptor callbacks instead. Constants: `src/board_a/usb_identity.h`.

## Collections and reports

One HID interface, one interrupt IN endpoint (64 bytes, polled every 1 ms), no OUT endpoint. One top-level collection per report:

| Report ID | Collection | Payload |
|---|---|---|
| 1 | JA, joystick of unit A | 33 bytes |
| 2 | JB, joystick of unit B | 33 bytes |
| 3 | JA2 (only with `kControllersA = 2`) | 33 bytes |
| 4 | JB2 (only with `kControllersB = 2`) | 33 bytes |
| 5 | keyboard | 8 bytes |

Collections are in that order (enabled joysticks, then the keyboard), so JA is listed first. Report IDs stay the same whichever joysticks are enabled. Collections added later go after the existing ones.

**Joystick report** (after the report ID byte):

| Bytes | Content |
|---|---|
| 0–15 | buttons 1–128: button *n* is bit (*n* − 1) % 8 of byte (*n* − 1) / 8 |
| 16–31 | 8 axes, 16-bit little-endian, in order X, Y, Z, Rx, Ry, Rz, Slider, Dial. Range 0–32767; centre 16384. |
| 32 | hat in bits 0–3: 0 = up, 1 = up-right, … 7 = up-left; 8 = centred (null state). Bits 4–7 are padding. |

The hat has its own byte; all 128 buttons stay available. The axis range is 15 bits so no game reads it as signed; the ADC has 12 bits anyway.

**Keyboard report** (6KRO, the standard layout): modifiers (bit *i* = usage `0xE0 + i`), a reserved byte, 6 key slots in ascending usage order. With more than 6 keys down (modifiers not counted), all six slots read `0x01` (ErrorRollOver), as the HID spec asks. Keys are HID usages `0x04`–`0xE7`.

`kControllersA` / `kControllersB` in `lib/core/hid_outputs.h` (default 1) add a second joystick per unit for when 128 buttons are not enough. Changing one changes the descriptor: raise `bcdDevice`, and expect to redo some in-game bindings.

## Sending

- `HidReportSender` packs every report on each call and sends at most one: a report that differs from the last one the endpoint accepted. When several have changed they take turns, so a constantly changing axis can't hold back the others.
- **Refresh:** every report is also sent unchanged at least every 10 ms (`HidSendTiming::refreshInterval`). Windows gives a program that opens a joystick only the reports sent after that, so without it a game started with a switch held on would see it off until something on that joystick changed. Changed reports go first; refreshes take turns among themselves. That's about 300 extra reports per second, well within the 1 kHz endpoint.
- A refused report stays pending and is offered again on the next call.
- Changes that are undone before they are sent cause no extra report.
- `UsbHid::poll()` only sends while the device is mounted, not suspended, and the endpoint is free. After a (re)connect or a resume, every report is sent once (`resendAll()`), because the host may have lost the state.
- Never waits for USB. Arduino's `USBHID::SendReport()` waits until the host has collected the report, so it is not used: reports go straight to TinyUSB's `tud_hid_n_report()`, which only queues them. The Arduino USB library is not used at all; the interface is registered with the core's `tinyusb_enable_interface()`.
- `GET_REPORT` requests are stalled (input reports go over the endpoint only); there are no output or feature reports.

## Flashing

- The upload does a 1200-baud touch on the console port, as before (`docs/build.md`). The port's VID is `1209` now, not Espressif's; if PlatformIO doesn't find the port, pass it with `--upload-port COMx`.
- If the firmware has crashed: hold **BOOT** while plugging in USB, then upload.

## Code

- `lib/core/joystick_outputs.*`: `JoystickOutputs`, `JoyButton` (1–128), `JoyAxis`, `HatDirection`.
- `lib/core/keyboard_outputs.*`: `KeyboardOutputs`, `Key`.
- `lib/core/hid_outputs.h`: `Outputs`, `Joystick`, `kControllersA`/`kControllersB`, `kJoysticks`.
- `lib/core/hid_reports.*`: report descriptor, report IDs, packing.
- `lib/core/hid_report_sender.*`: which report goes out next.
- `lib/core/hid_names.*`: console names of joysticks, axes and hat directions.
- `src/board_a/usb_hid.*`: HID interface registration, TinyUSB HID callbacks, `UsbHid`.
- `src/board_a/usb_descriptors.cpp`, `usb_identity.h`: device descriptor and strings.
- `src/board_a/usb_stack.h`: the core's TinyUSB header, with its warnings silenced.
- `src/board_a/hid_test_command.*`: the `hid` console command and the manual outputs.

Tests: `test/test_hid_outputs`, `test/test_hid_reports` (includes a descriptor walker that checks every report's size against the descriptor), `test/test_hid_report_sender`.
