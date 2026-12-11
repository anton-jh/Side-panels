# Debouncing (plain digital inputs)

Debounces the shift-register inputs, 8 bits per module. Algorithm: "confirm, then lock out".

1. A bit changes once its raw value has differed from the stable value continuously for **confirm** time. A shorter glitch (EMI, a rare double-clocked read) is ignored, and every return to the stable value restarts the time.
2. After a change, the bit is frozen for **lockout** time. Contact bounce in that window is ignored.
3. If the raw value still differs when the lockout ends, and has differed for at least the confirm time, the change is accepted right away. A press shorter than the lockout is therefore not lost; its release just comes late.

| Parameter | Default | Note |
|---|---|---|
| confirm | 300 µs | 2 samples at the scanner's 5 kHz |
| lockout | 8 ms | |

Latency is about the confirm time. Times are in microseconds, not samples, so the result doesn't change with the scan rate (tested at 10 kHz and 5 kHz). Contact bounce shorter than the confirm time never gets accepted; the change then comes when the bounce stops, plus the confirm time.

The first update after boot is taken as the stable state as it is: no edges, no lockout.

Input and output are logical levels (1 = active): one byte per module in chain order, bit 7 = J1 pin 1 (FIRMWARE_PLAN.md §1.2). The input processor inverts the raw chain bits (raw 0 = active) before passing them in (`docs/scanner.md`).

Cost: each update XORs every byte with its stable byte. Only bits that differ, or differed in the previous update, need any work, which is almost always none.

One timing applies to a whole bank; there is no per-input timing (e.g. a longer lockout for old toggle switches).

Code: `lib/core/debounce.h` (`DebounceBank`, `DebounceTiming`). Time type: `lib/core/scan_time.h` (`Micros`, microseconds since boot, 64-bit). Tests: `test/test_debounce`.
