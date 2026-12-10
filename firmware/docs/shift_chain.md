# Shift-register chain

How the firmware reads the 74HC165 modules (FIRMWARE_PLAN.md §1.2, §1.3, §4.1).

## Chain order

- Module 1 is plugged into the main board's J3; module N is the far end.
- Each read gives one byte per module in chain order, then 2 **tail bytes** clocked past the last module.
- Bit 7 of a byte is J1 pin 1 (D7, read first), bit 0 is J1 pin 8.
- Raw levels: 1 = high = inactive (pull-up), 0 = active (switched to GND).
- Module count per unit: `numModules` in `config/wiring_a.h` (11) and `config/wiring_b.h` (6).

## Tail bytes

- The last module's DS has a jumper to 3V3, so bits past the end of the chain read 1. Both tail bytes read `ff`.
- `SR_Q7` has the ESP32's internal pull-down, so with no chain at all every byte reads `00`.
- Tail not `ff`:

| Tail bytes | Likely cause |
|---|---|
| `00 00` | no chain: module 1 not plugged in, or Q7 broken between module 1 and the main board |
| bits that follow your inputs | the chain is longer than `numModules`: the tail shows the next module's inputs |
| `00`, or random, from some byte on | DS jumper missing on the last module, or a broken Q7/DS link between two modules |

- If `numModules` is larger than the real chain, the module rows past the real end read `ff` ("nothing pressed") and the tail is still `ff`. `raw` cannot tell this apart from untouched modules: press a button on the last module to check.

## Read sequence

Bit-banged on GPIO4 (PL), GPIO5 (CP) and GPIO6 (Q7), `lib/hal/shift_chain.*`:

1. AUX2 (GPIO11) high.
2. PL low for 1 µs: every module latches its inputs. Q7 now shows module 1's J1 pin 1.
3. PL high, wait 1 µs.
4. 8 × (modules + 2) times: sample Q7, CP high for 0.5 µs, CP low for 0.5 µs. The 74HC165 shifts on the rising edge, so each sample is taken a full half period after the previous shift.
5. AUX2 low.

- Clock: 1 MHz. Unit A (11 modules + 2 tail bytes = 104 bits) takes about 107 µs per read, unit B (64 bits) about 67 µs.
- Interrupts are not blocked. One that lands mid-read only stretches a clock phase; the 74HC165 doesn't care.
- PL and CP use the weakest drive strength (`GPIO_DRIVE_CAP_0`). With the 47 Ω series resistors this slows the edges, so CP rings less: the 74HC165's clock input has no Schmitt trigger, and ringing could shift twice.
- PL idles high, CP idles low.

## Who reads the chain

- Only the `raw` console command for now: once per `raw`, and once per console pass (about 1 kHz) during `raw watch`. Reads run on core 0 in `loop()`.
- The scanner task on core 1 (M3) will be the only reader once it exists.

## Console

- `raw`: one read; a row per module and tail byte; then `tail_ok`, `reads`, `tail_errors` (reads by `raw` whose tail wasn't `ff`) and `pin_setup` (failed GPIO setup calls at boot, always 0). See `docs/console.md`.
- `raw watch`: the same rows, then one line per pin change until Enter: `12345 ms  M3 pin 5  1 -> 0`. No debouncing, so contact bounce shows up as several lines.

## Checking with a logic analyzer

An 8-channel 24 MHz USB analyzer works with **PulseView** (sigrok, free). In PulseView, pick the
`fx2lafw` driver; the cheap 8-channel 24 MHz analyzers use it.

1. Connect the analyzer's GND to board GND (the J1 GND screw).
2. Channels, at the **last** module of the chain (the far end, where ringing is worst):
   - D0: CP (pin 2 of the 5-pin socket/header)
   - D1: PL (pin 3)
   - D2: Q7 at the main board (J3 pin 4), or DS of any module
   - D3: AUX2 (J4)
3. Sample rate 12 or 24 MHz, 1 M samples. Trigger on D3 rising.
4. Run `raw watch` on the console so the chain is read about 1000 times a second.
5. Look for:
   - exactly 8 × (modules + 2) CP pulses per AUX2-high window (104 on unit A, 64 on unit B);
   - no extra short pulses or glitches on CP, and none on PL while CP is running;
   - PL low for about 1 µs before the first CP pulse.

A 24 MHz analyzer only sees glitches longer than about 40 ns. Ringing shorter than that needs a
scope; if reads are wrong while the analyzer looks clean, suspect that.

## Code

- `lib/core/raw_chain.*`: one chain read; tail check.
- `lib/core/raw_chain_view.*`: the `raw` rows and change lines.
- `lib/hal/shift_chain.*`: pin setup and the bit-banged read.
- `lib/hal/raw_command.*`: the `raw` console command.
