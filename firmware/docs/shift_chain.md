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
4. 8 × (modules + 2) times: sample Q7, CP high for 0.25 µs, CP low for 0.25 µs. The 74HC165 shifts on the rising edge, so each sample is taken a full half period after the previous shift.

Edge timing: each edge is due a fixed time after the previous one on a timeline that starts with the read, so the GPIO register accesses (about 0.1 µs each) happen inside the waits instead of adding to them. When an edge runs late (an interrupt, or a register access that takes longer), the next one still comes at least 100 ns after it: the timeline restarts from the late edge and never catches up with short pulses.
5. AUX2 low.

- Clock: 2 MHz nominal, so a read fits a scanner tick together with an ADC conversion. Measured on unit A (11 modules + 2 tail bytes = 104 bits): about 62 µs per read. The register accesses after each sample take longer than the 100 ns minimum gap allows for, so some half periods stretch a little. Unit B (64 bits) should take about 40 µs (not measured).
- Interrupts are not blocked. One that lands mid-read only stretches a clock phase; the 74HC165 doesn't care.
- PL and CP use the weakest drive strength (`GPIO_DRIVE_CAP_0`). With the 47 Ω series resistors this slows the edges, so CP rings less: the 74HC165's clock input has no Schmitt trigger, and ringing could shift twice.
- PL idles high, CP idles low.

## Who reads the chain

- Only the scanner task on core 1, once per tick (5 kHz, `docs/scanner.md`). It counts reads whose tail isn't `ff`.
- The `raw` command shows the last read from the scanner's snapshots, which come every 0.8 ms.

## Console

- `raw`: the last read; a row per module and tail byte; then `tail_ok`, `reads` (scanner reads since boot), `tail_errors` (of those, reads whose tail wasn't `ff`) and `pin_setup` (failed GPIO setup calls at boot, always 0). See `docs/console.md`.
- `raw watch`: the same rows, then one line per pin change until Enter: `12345 ms  M3 pin 5  1 -> 0`. No debouncing, so contact bounce shows up as several lines; a bounce shorter than about 1 ms can fall between two snapshots.

## Checking with a logic analyzer

An 8-channel 24 MHz USB analyzer works with **PulseView** (sigrok, free). In PulseView, pick the
`fx2lafw` driver; the cheap 8-channel 24 MHz analyzers use it.

1. Probes. CP, PL and GND go to the **last** module of the chain (the far end, where ringing is worst), in the free pins of its J2 socket next to the DS jumper. GND there, not at J1: a long ground wire makes edges look like they ring.

| Analyzer | Signal | Where |
|---|---|---|
| GND | GND | last module, J2 pin 1 |
| D0 | CP | last module, J2 pin 2 |
| D1 | PL | last module, J2 pin 3 |
| D2 | Q7 | main board, J3 pin 4 (optional) |
| D3 | AUX2 | main board, J4 pin 7 |

2. Sample rate 24 MHz, 1 M samples. Trigger on D3 rising.
3. The scanner reads the chain every 200 µs on its own; no console command is needed.
4. To count CP pulses, add PulseView's **Counter** decoder: data D0, reset D3. It counts both edges by default, so a read shows twice the pulse count.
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
