# 1:1 test mapping (unit A)

Unit A's bench test mapping: every input of both units goes straight to a fixed joystick output, so each input can be checked in a joystick tester. Unit A's inputs are on JA, unit B's on JB, with the same layout. It is not a master mode and doesn't use the mapping engine. Mode 0 replaces it once the mapping engine exists (FIRMWARE_PLAN.md §7.4, M6).

## Layout

Each unit's layout comes from its wiring table (unit A has both tables), with N modules, R rotaries and E encoders:

| Input | Output |
|---|---|
| module *m*, J1 pin *p* | button (*m* − 1)·8 + *p*: M1 = 1–8, M2 = 9–16, … up to 8N |
| rotary *r* (wiring-table order, from 0), position 1–12 | the next 12 buttons per rotary: 8N + 12*r* + position |
| encoder *e* (wiring-table order, from 0) | the next 4 buttons per encoder: one of them is pressed, by the count modulo 4 |
| analog channel 0–7 | axis X, Y, Z, Rx, Ry, Rz, Slider, Dial: 0–3100 mV → 0–32767 |

Today, unit A (11 modules, 1 rotary, 1 encoder): terminals 1–88, the rotary 89–100, the encoder 101–104. Unit B (6 modules): terminals 1–48.

- Pins of encoders and rotaries give no terminal button. They change with every step and with the rotary phase; their decoded values have their own buttons.
- An encoder's pressed button moves one step per click: up through its four buttons clockwise (with `invert` set in the wiring table: down), wrapping from the fourth to the first.
- An unknown rotary position (before the first decode, or not fitted) presses no button.
- 3100 mV is the top of the ADC's usable range (`docs/analog.md`); higher readings are clamped. Unused channels read 0, so their axes sit at 0.
- The master-mode, filter and zero switches are still plain chain bits, so they show as JA buttons too.
- Only the modules in the wiring table count, even if unit B reports more (other wiring: the LED and `link` warn), so terminals never land on rotary buttons.
- The remaining buttons, both hats and the keyboard are unused.
- `fitsOneToOne()` checks each wiring table at compile time: 8N + 12R + 4E ≤ 128. With 11 modules and 3 rotaries, one encoder fills all 128.

## Neutral

A unit's joystick is neutral (buttons released, axes centred) until its state is `ready`, and:

- unit A: while its scanner is stalled (`docs/scanner.md`);
- unit B: while it is absent, not ready yet, or its scanner is stalled (it then sends nothing; `docs/link.md`). Its outputs come back with its next valid state.

## In use

`loop()` maps unit A's latest scanner snapshot and unit B's current state and hands the result to the HID sender (`docs/usb_hid.md`), unless the console has switched to manual outputs (`hid manual on`, `docs/console.md`). The `hid` view shows what is being reported.

`joy.cpl` shows only 32 buttons per joystick; use a tester that shows all 128.

Code: `lib/core/one_to_one_map.*` (`OneToOneMap`, `OneToOneJoystick`, `fitsOneToOne`), `src/board_a/main.cpp`. Tests: `test/test_one_to_one_map`.
