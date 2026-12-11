# Scanner (schedule and input processing)

Reads the shift-register chain and the 74HC4051 on core 1 and turns them into the unit's `InputState` (FIRMWARE_PLAN.md §3, §4). Both units run the same code; the wiring table (`docs/wiring.md`) says what is on which chain bit.

- `lib/core`: when to read, under which mux channel (`ScanSchedule`), what happens to each read (`InputProcessor`), and one tick end to end (`ScanLoop`).
- `lib/hal`: the task on core 1 and the handover to core 0 (`ScannerTask`). The chain read is in `docs/shift_chain.md`, the ADC in `docs/analog.md`.

## Schedule

`ScanSchedule` (FIRMWARE_PLAN.md §4.2):

```
tick = 200 µs (5 kHz)   slot = 4 ticks (one mux channel)   frame = 8 slots = 6.4 ms

slot:     0  1  2  3  4  5  6  7
channel:  0  1  3  2  6  7  5  4      Gray order: one address line changes per step
phase:    1  1  1  1  2  2  2  2      ADDR2 is also the rotary phase line (§1.5)

every tick:            read the chain, then one ADC conversion on the channel
last tick of a slot:   then average the slot's conversions, then switch the mux to the next channel
```

- Address and phase change only right after the last read of a slot, so every chain read and ADC conversion comes at least a whole tick after a change: always settled.
- The phase changes twice per frame (channel 2 → 6 and 4 → 0).
- `poll(now)` returns the tick to run, or nothing. The caller sets the mux to `firstChannel()` before the first poll; the first poll only starts the clock, so the first read is a whole tick later.
- A tick a little late (less than a whole period) keeps the grid: the next one is still due on time.
- **Overrun:** a tick a whole period late or more. It runs once, is counted, and the clock restarts from now. Missed ticks are never run back to back to catch up, because that would read right after a mux change with no settle time. The channel sequence just continues where it was.

| Setting | Default | Note |
|---|---|---|
| `tick` | 200 µs | chain reads at 5 kHz, enough for hand-turned encoders (FIRMWARE_PLAN.md §5.2). A tick holds a chain read (about 62 µs on unit A) and an ADC conversion (about 47 µs). |
| `ticksPerSlot` | 4 | 4 conversions averaged per visit; each analog channel is visited every 6.4 ms (≈ 156 Hz) |

- No conversion is thrown away: the first one in a slot comes a whole tick after the switch, and M2 measured no difference even with no wait at all (`docs/analog.md`).

## Input processing

`InputProcessor`, built from the unit's `ScannerWiring`:

| Call | What it does |
|---|---|
| `onChainRead(raw, tick, now)` | one chain read: a byte per module, raw levels (0 = active) |
| `onAnalog(channel, mv, now)` | the averaged, calibrated reading of one mux visit |
| `fill(state, now)` | writes the scanned fields of `InputState` |

Each chain read:

1. **Bytes:** only the first `numModules` bytes are used. Missing bytes read as inactive, like bits past the end of the chain (FIRMWARE_PLAN.md §1.3).
2. **Debouncing:** all chain bits, inverted to logical (1 = active), go through one `DebounceBank` (`docs/debounce.md`). That is `InputState.board`.
3. **Encoders:** each encoder's two contacts, logical, from every read, not debounced (`docs/encoders.md`).
4. **Rotaries:** the six switch pins of each rotary, as raw levels, from every read. A **pair** is the last read before a phase change and the first read after it, one tick (200 µs) apart: two pairs per frame, one every 3.2 ms. The short gap leaves little time for the contacts to move between the two halves, so phase mixes (`docs/rotary12.md`) are rare. Each pair goes to the rotary's decoder.

Analog readings of `Unused` channels are dropped and read 0; `Used` channels go through an `AnalogFilter` each (`docs/analog_filter.md`).

### What `fill()` writes

| Field | Source |
|---|---|
| `wiringHash` | `wiringHash()` of the wiring table |
| `ready` | at least 50 ms since the first chain read: every debouncer and filter has filled |
| `numModules`, `board` | the wiring table, the debounced bits (0 past `numModules`) |
| `numEncoders`, `encoderCount` | the wiring table, the decoders (0 past `numEncoders`) |
| `rotaryPos` | 0–11, or −1 while unknown and for rotaries not in the table |
| `analogMv` | the filters; 0 before the first sample and for unused channels |
| `diagnostics.invalidRotaryCodes`, `encoderSkippedStates`, `analogOutOfOrder` | totals over all decoders and filters, wrapping at 16 bits |

`diagnostics.scanOverruns` is set by the scan loop (from `ScanSchedule::overruns()`). `bootId`, `buildId` and `diagnostics.linkRxErrors` are left as they are: unit B sets them on core 0 before sending its state (`docs/link.md`), and they stay 0 in the snapshot.

A table that fails `wiringIsValid()` doesn't compile in a wiring file. The processor still clamps the counts to the board limits, so such a table can never index past its arrays.

## Scan loop

`ScanLoop` runs one tick per `poll()` (`lib/core/scan_loop.h`). The hardware is a template parameter (`ScanHardware`): the ESP32 version in `ScannerTask`, a fake in the tests. `now()` from the hardware is the only clock it sees.

Each tick:

1. Read the chain; pass the module bytes to `InputProcessor`. A tail that isn't `ff` is counted (`docs/shift_chain.md`).
2. One ADC conversion; a failed one is counted and left out.
3. Last tick of a slot: the rounded average of the slot's good conversions, converted to mV, goes to `InputProcessor` and into the snapshot. A visit with no good conversion, or whose mV conversion fails, is dropped and counted. Then the mux switches.
4. First tick of a slot (every 4th tick, 1.25 kHz): **publish** a snapshot. Publishing (about 12 µs) and finishing a visit (about 20 µs) never share a tick.

### Snapshot

`ScannerSnapshot` (`lib/core/scanner_snapshot.h`), what core 0 sees:

| Field | Holds |
|---|---|
| `sequence` | publishes since boot; 0 = nothing yet |
| `at` | time of the publishing tick |
| `state` | the unit's `InputState` (`scanOverruns` filled in) |
| `chain` | the last raw chain read, with its tail bytes |
| `visitMv`, `visits` | each channel's last visit in mV, and visits per channel since boot |
| `stats` | first tick time, ticks, overruns, tail errors, ADC errors, the longest tick's work in µs since boot and over the last whole second |

## Task on core 1

`ScannerTask` (`lib/hal/scanner_task.*`):

- Owns the shift chain and the mux/ADC. Nothing else touches them after `begin()`.
- `begin()` (from `setup()`) sets up the pins and the ADC, sets the mux to the first channel and starts the task: pinned to core 1, priority `configMAX_PRIORITIES - 1`, 4 KB stack. It runs for the whole runtime.
- The task polls `ScanLoop` in a busy loop and never blocks or yields. The task watchdog doesn't watch core 1's idle task, so that is allowed.
- Priority: the core's USB task (`usbd`) is unpinned at `configMAX_PRIORITIES - 1`. At a lower priority it could preempt the scanner on core 1; at the same priority FreeRTOS runs it on core 0 instead.
- **Handover:** each published snapshot is copied into one buffer under a `portMUX` spinlock. `snapshot()` copies it out under the same lock. A copy is 312 bytes; on unit A the scanner's side takes at most about 9 µs, outside the tick's measured work.
- AUX0 (GPIO13, J4) toggles at the start of every tick, for a logic analyzer. AUX2 is high during the chain read, AUX1 during the conversion.

Measured on unit A (11 modules), average per tick: chain read 62 µs, input processing 4 µs, conversion 47 µs; plus finishing a visit (about 20 µs) on the last tick of a slot, or publishing (about 12 µs) on the first. The longest tick per second on unit A, with HID running: median 135 µs, max 145 µs while the console is idle; median 148 µs, max about 180 µs while it prints (one 222 µs seen in about 150 samples). Of the 200 µs. `stats` shows the longest one since boot (`scan_longest_us`, about 230 µs: one slow tick at start-up) and over the last whole second (`scan_recent_us`).

## Code in IRAM

Everything the scanner task runs is placed in IRAM by a build hook (`docs/build.md`), so it doesn't depend on the instruction cache.

- The S3 has a 16 KB instruction cache, shared by both cores. Code that core 0 runs often, mainly TinyUSB's HID sending and console output, pushed the scanner's code out of it. The scanner's pure-CPU work then ran 2–3× slower.
- Measured on unit A, longest tick per second, 60 samples while the console printed: from flash, median 180 µs and max 243 µs, with 5 samples over 200 µs; from IRAM, median 148 µs and max 178 µs. With the console idle: median 157 → 135 µs.
- Without HID sending, the scanner runs at about 122 µs from either place.
- Known issue: the ESP-IDF ADC driver (`adc_oneshot_read`, `adc_cali_raw_to_voltage`) ships precompiled and runs from flash, so the conversion phase and the end of a visit still slow down while core 0 is busy (conversion 47 → up to about 80 µs).
- Known issue: in an instrumented IRAM build, the chain read took about 5 µs longer than from flash (66 vs 61 µs), with spikes to about 85 µs while HID was sending. Not explained yet.
- Core 0 also takes the link's UART interrupts (`docs/link.md`): up to about 1000 per second on unit A, about 50 on unit B. The ESP-IDF handler runs from flash. Measured with unit B sending about 100 frames per second (`stats` sampled 3 s apart, console idle): unit A's longest tick per second 133–152 µs (132–143 µs without the link), unit B's 95–96 µs (unchanged). Not measured at the 500 frames per second that constantly changing inputs would give.

## Stall

`ScannerWatchdog` (`lib/core/scanner_watchdog.h`) runs in each unit's `loop()` on core 0:

- The scanner is live while the snapshot's `sequence` has changed within the last 50 ms (`kScannerStallTimeout`) of core 0's time. Snapshots come every 0.8 ms, so that is about 60 missed publishes.
- The first `update()` starts the clock, so a scanner that never publishes counts as stalled 50 ms after the first `loop()`.
- While stalled, unit A maps a neutral `InputState` (not `ready`), so every output is neutral (`docs/one_to_one.md`). Stale inputs are never reported.
- The LED shows steady red (`docs/status_led.md`). `stats` shows `scan_stalled` and `scan_stalls`, the number of stalls since boot (`docs/console.md`).
- As soon as the sequence moves again, the scanner is live again and the inputs come back.

Code: `lib/core/scan_schedule.*` (`ScanSchedule`, `ScanTiming`, `ScanTick`, `MuxChannel`, `RotaryPhase`), `lib/core/input_processor.*` (`InputProcessor`, `InputProcessorConfig`), `lib/core/scan_loop.h` (`ScanLoop`, `ScanHardware`, `ScanLoopConfig`), `lib/core/scanner_snapshot.h`, `lib/core/scanner_watchdog.h`, `lib/hal/scanner_task.*`. Tests: `test/test_scan_schedule`, `test/test_input_processor`, `test/test_scan_loop`, `test/test_scanner_watchdog`.
