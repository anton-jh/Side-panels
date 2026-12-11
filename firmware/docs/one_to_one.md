# 1:1 test mapping (unit A)

Unit A's bench test mapping: every local input goes straight to a fixed joystick output, so each input can be checked in a joystick tester. It is not a master mode and doesn't use the mapping engine. Mode 0 replaces it once the mapping engine exists (FIRMWARE_PLAN.md §7.4, M6).

## Layout

| Input | Output |
|---|---|
| module *m*, J1 pin *p* | JA button (*m* − 1)·8 + *p*: M1 = 1–8, M2 = 9–16, … M12 = 89–96 |
| analog channel 0–7 | JA axis X, Y, Z, Rx, Ry, Rz, Slider, Dial: 0–3100 mV → 0–32767 |
| rotary *r* (wiring-table order, from 0), position 1–12 | JB button *r*·12 + position: rotary 0 = 1–12, rotary 1 = 13–24, … rotary 3 = 37–48 |
| encoder *e* (wiring-table order, from 0), *e* < 8 | JB axis *e* (X, Y, …): centre + 1024 per click, wrapping |

- Pins of encoders and rotaries give no JA button. They change with every step and with the rotary phase; their decoded values are on JB.
- The master-mode, filter and zero switches are still plain chain bits, so they show as JA buttons too.
- 3100 mV is the top of the ADC's usable range (`docs/analog.md`); higher readings are clamped. Unused channels read 0, so their axes sit at 0.
- An encoder's axis covers the whole range in 32 clicks, then wraps. Turning it clockwise moves the axis up (with `invert` set in the wiring table: down).
- An unknown rotary position (before the first decode, or not fitted) presses no button.
- JA buttons 97–128, JB buttons 49–128, both hats and the keyboard are unused.
- Until the scanner's state is `ready`, and while the scanner is stalled (`docs/scanner.md`), everything is neutral: buttons released, axes centred.
- Unit B is not mapped. JB carries unit A's rotaries and encoders until unit B gets JB with the link (M5).
- `fitsOneToOne()` checks the wiring table at compile time: at most 8 encoders.

## In use

`loop()` maps the latest scanner snapshot and hands the result to the HID sender (`docs/usb_hid.md`), unless the console has switched to manual outputs (`hid manual on`, `docs/console.md`). The `hid` view shows what is being reported.

`joy.cpl` shows only 32 buttons per joystick; use a tester that shows all 128.

Code: `lib/core/one_to_one_map.*` (`OneToOneMap`, `fitsOneToOne`), `src/board_a/main.cpp`. Tests: `test/test_one_to_one_map`.
