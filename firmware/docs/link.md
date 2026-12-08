# Link (unit A ↔ unit B)

Unit B sends its whole input state to unit A over the Cat5 cable (UART), and unit A sends a heartbeat back. Every frame carries the full truth, never deltas, so a lost or repeated frame does no harm and nothing is ever acknowledged or resent.

This page covers the hardware-free part in `lib/core`. The UART itself (UART1, TX GPIO43, RX GPIO44, 1 Mbaud) is not written yet (M5).

## Frames

```
COBS( type | seq | payload | CRC-16 ) 0x00
```

| Field | Size | Note |
|---|---|---|
| type | 1 | 1 = STATE (B → A), 2 = HEARTBEAT (A → B) |
| seq | 1 | counts up per frame, wraps; only used to count lost frames |
| payload | 0–128 | see below |
| CRC-16 | 2 | CRC-16/CCITT-FALSE over type, seq and payload, little-endian |

- **COBS** (Consistent Overhead Byte Stuffing) removes every `0x00` from the frame, so `0x00` only ever marks the end of a frame. After any garbage (the other unit's boot log, a cable pulled mid-frame) the receiver starts over at the next `0x00`.
- The receiver takes one byte at a time. Anything that isn't a valid frame is dropped and counted: COBS error, CRC error, too short, too long (no delimiter within the largest frame size), unknown type. An empty frame (two `0x00` in a row) is ignored.
- Garbage with no `0x00` before the next frame costs that one frame (one counted error), never more.
- Every boot, reset or plug-in of either unit normally adds a few errors: the other unit's ROM boot log (115200 baud, read at 1 Mbaud) and half-sent frames. Only errors that keep rising while both units run are a problem.

## STATE payload (unit B → unit A)

`InputState` (`lib/core/input_state.h`), written field by field as little-endian bytes. The struct is never copied as raw memory.

| Field | Bytes | Note |
|---|---|---|
| bootId | 4 | random per boot; a change means unit B rebooted |
| wiringHash | 4 | hash of the scanner part of unit B's wiring table (computed from M3; 0 until then) |
| buildId | 4 | `docs/build.md` |
| flags | 1 | bit 0 = ready (debouncers and filters have filled) |
| numModules | 1 | 1–12 |
| numEncoders | 1 | 0–32 |
| board | numModules | debounced chain bits, logical (1 = active), byte = module, bit 7 = J1 pin 1 |
| encoder counters | 2 × numEncoders | cumulative, wrapping `int16_t` |
| rotary positions | 4 | 0–11, or −1 = unknown / not fitted |
| analog | 8 × 2 | filtered millivolts, 4051 channel order |
| diagnostics | 5 × 2 | totals since boot, wrapping: invalid rotary codes, encoder skipped states, analog out-of-order samples, scan overruns, link RX errors (unit B's receiver errors plus invalid heartbeats) |

45 bytes plus the variable part: at most 121 bytes, 125 with type, seq and CRC, 127 on the wire with the COBS byte and the delimiter.

`encodeState` refuses a state with counts outside the board limits, including 0 modules (the scanner hasn't published yet), so such a state is never sent.

A and B are always built from the same commit, so there is no versioning. A payload is rejected (counted as an invalid state) if anything doesn't match exactly: the length for the counts it claims, a count beyond the board limits, a rotary position outside −1..11, an unknown flag bit.

## HEARTBEAT payload (unit A → unit B)

| Field | Bytes |
|---|---|
| buildId | 4 |

Exactly 4 bytes, or it is rejected. More fields (master mode, zero state, LED commands) come with the mapping (M6).

## Sending (unit B)

`StateSender` turns the current state into a frame when it is due:

- as soon as anything changed (the encoded bytes differ from the last ones sent), but at most every **2 ms** (500 frames/s);
- at least every **10 ms**, even if nothing changed.

A change that reverts before it was sent is not sent. A state that can't be encoded is not sent and is counted; unit A then sees unit B as absent. Worst case ≈ 127 bytes × 500/s ≈ 64 kB/s, within the ~100 kB/s of 1 Mbaud.

Unit A sends a heartbeat every **20 ms** (written with the UART, M5).

## Presence

A unit counts as present while its last valid frame is less than a timeout old: **50 ms** for unit B as seen by unit A (5 missed STATE frames), **100 ms** for unit A as seen by unit B (5 missed heartbeats). Invalid frames don't count.

## Unit B as seen by unit A

`RemoteInput` takes every valid STATE frame.

- `present(now)`: a valid STATE frame arrived within 50 ms (for the LED's "unit B absent").
- `current(now)`: unit B's state, or **nothing** while unit B is absent or not ready yet. Remote inputs are then neutral; stale data is never returned.
- `session()`: counts up each time unit B's state becomes usable: first appearance, return after an absence, or a reboot (new `bootId`). A reboot counts once, even though the rebooted unit first sends not-ready states. The mapping re-baselines encoder counters, positions and edges when the number changes, so nothing fires by itself.
- `wiringMismatch(now)`, `buildMismatch(now)`: unit B, while present, has other wiring or another build than unit A expects (`RemoteExpectations`). Unit A warns (LED, console) and keeps using the data. The warnings end when unit B is gone.
- Counters: invalid states, and lost frames (gaps in seq while unit B stayed present with the same `bootId`; gaps across an absence or a reboot don't count).

Latency, unit B input to USB: debounce 0.3 ms + ≤ 1 ms core handover on unit B + ≤ 2 ms send interval + ≈ 1.3 ms on the wire + ≤ 1 ms mapping + ≤ 1 ms USB ≈ 3–7 ms.

Code (`lib/core`): `input_state.h`, `crc16.*`, `cobs.*`, `link_frame.*` (`encodeFrame`, `FrameReceiver`), `link_messages.*` (`encodeState`, `parseState`, `Heartbeat`), `state_sender.*`, `link_presence.h`, `remote_input.*`. Tests: `test/test_crc16`, `test_cobs`, `test_link_frame`, `test_link_messages`, `test_state_sender`, `test_link_presence`, `test_remote_input`.
