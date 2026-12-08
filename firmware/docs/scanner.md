# Scanner (schedule and input processing)

Reads the shift-register chain and the 74HC4051 on core 1 and turns them into the unit's `InputState` (FIRMWARE_PLAN.md §3, §4). Both units run the same code; the wiring table (`docs/wiring.md`) says what is on which chain bit.

This page covers the hardware-free part in `lib/core`: when to read, under which mux channel, and what happens to each read. The timed task on core 1, the chain read and the ADC are not written yet (M1–M3).

## Schedule

`ScanSchedule` (FIRMWARE_PLAN.md §4.2):

```
tick = 100 µs (10 kHz)   slot = 3 ticks (one mux channel)   frame = 8 slots = 2.4 ms

slot:     0  1  2  3  4  5  6  7
channel:  0  1  3  2  6  7  5  4      Gray order: one address line changes per step
phase:    1  1  1  1  2  2  2  2      ADDR2 is also the rotary phase line (§1.5)

every tick:            read the chain
last tick of a slot:   then the ADC on the channel, then switch the mux to the next channel
```

- Address and phase change only right after the last read of a slot, so every chain read and ADC conversion comes at least a whole tick after a change: always settled.
- The phase changes twice per frame (channel 2 → 6 and 4 → 0).
- `poll(now)` returns the tick to run, or nothing. The caller sets the mux to `firstChannel()` before the first poll; the first poll only starts the clock, so the first read is a whole tick later.
- A tick a little late (less than a whole period) keeps the grid: the next one is still due on time.
- **Overrun:** a tick a whole period late or more. It runs once, is counted, and the clock restarts from now. Missed ticks are never run back to back to catch up, because that would read right after a mux change with no settle time. The channel sequence just continues where it was.

| Setting | Default | Note |
|---|---|---|
| `tick` | 100 µs | chain reads at 10 kHz; encoders need 5–10 kHz (FIRMWARE_PLAN.md §5.2) |
| `ticksPerSlot` | 3 | each analog channel is read every 2.4 ms (≈ 417 Hz) |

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
4. **Rotaries:** the six switch pins of each rotary, as raw levels, from every read. A **pair** is the last read before a phase change and the first read after it, one tick (100 µs) apart: two pairs per frame, one every 1.2 ms. The short gap leaves little time for the contacts to move between the two halves, so phase mixes (`docs/rotary12.md`) are rare. Each pair goes to the rotary's decoder.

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

`bootId`, `buildId`, `diagnostics.scanOverruns` (from `ScanSchedule::overruns()`) and `diagnostics.linkRxErrors` are set by the caller and left as they are.

A table that fails `wiringIsValid()` doesn't compile in a wiring file. The processor still clamps the counts to the board limits, so such a table can never index past its arrays.

Code: `lib/core/scan_schedule.*` (`ScanSchedule`, `ScanTiming`, `ScanTick`, `MuxChannel`, `RotaryPhase`), `lib/core/input_processor.*` (`InputProcessor`, `InputProcessorConfig`). Tests: `test/test_scan_schedule`, `test/test_input_processor`.
