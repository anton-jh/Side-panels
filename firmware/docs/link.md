# Link (unit A ↔ unit B)

Unit B sends its whole input state to unit A over the Cat5 cable (UART), and unit A sends a heartbeat back. Every frame carries the full truth, never deltas, so a lost or repeated frame does no harm and nothing is ever acknowledged or resent.

The protocol and the logic on both ends are in `lib/core` and tested on the PC; the UART driver is `lib/hal/link_uart.*`.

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
- Every boot, reset or plug-in of either unit adds errors on the other unit. Its ROM boot log (115200 baud) has low bits nine times longer than a bit at 1 Mbaud, so the receiver mostly sees breaks: about 350 `uart_break` per boot, measured both ways. A half-sent frame adds an `rx_*` error. Only errors that keep rising while both units run are a problem.

## STATE payload (unit B → unit A)

`InputState` (`lib/core/input_state.h`), written field by field as little-endian bytes. The struct is never copied as raw memory.

| Field | Bytes | Note |
|---|---|---|
| bootId | 4 | random per boot; a change means unit B rebooted |
| wiringHash | 4 | hash of the scanner part of unit B's wiring table (`docs/wiring.md`) |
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

## UART

UART1, 8N1 at **1 Mbaud** (`kLinkBaud`), TX on GPIO43 and RX on GPIO44 on both units: R2/R3 are fitted crossed on board B, so neither unit swaps pins (FIRMWARE_PLAN.md §1.1). The UART clock (APB, 80 MHz) divides to 1 Mbaud exactly. The ESP-IDF UART driver is used directly, not Arduino's `HardwareSerial`, whose `write` waits when its buffer is full.

`LinkUart` never blocks, allocates only in `begin()`, and does bounded work per `poll()`. It runs in Arduino's loop task on core 0; the driver's interrupt runs on core 0 too.

- **Receiving:** the driver's interrupt moves bytes into a 1 KB ring (at least 10 ms of the line's full rate). Each `poll()` takes at most 256 bytes out of it (about 2.5 ms of the line) and feeds them to the `FrameReceiver`, which hands each valid frame to the unit's consumer.
- **Line errors:** the driver's events are read without waiting, at most 32 per poll: framing errors (wrong baud rate or a bad signal), FIFO overflows and a full ring (bytes lost), and breaks. They are only counted; the receiver resyncs at the next delimiter by itself.
- **Sending:** no driver transmit buffer. `send()` keeps one frame and writes what fits into the 128-byte hardware FIFO (`uart_tx_chars`, which returns at once); `poll()` writes the rest. A frame is at most 127 bytes and takes 1.3 ms on the wire. While a frame is still going out, a new one is refused whole and counted (`tx_dropped`): a frame is sent whole or not at all. Unit B sends at most every 2 ms, unit A every 20 ms.
- RX has the internal pull-up on, so an unplugged cable reads idle, not noise.
- Once UART1 takes GPIO43, UART0's log output (ESP-IDF and Arduino error logs) no longer reaches the pin. Only the boot log before that does.
- A failed driver call at boot is counted (`link_setup`) and the link stays silent.

## Sending (unit B)

Every loop pass, unit B gives its scanner's latest state to the `StateSender`, after adding the fields the scanner doesn't fill: `bootId` (`esp_random()` at boot), `buildId`, and `diagnostics.linkRxErrors` (its frame receiver errors, line errors and invalid heartbeats, wrapping at 16 bits).

- Before the scanner's first snapshot and while the scanner is stalled (`docs/scanner.md`), nothing is sent: unit A then sees unit B as absent and keeps its inputs neutral. When the scanner comes back, the next state goes out at once.
- Unit B sends whether or not unit A's heartbeats arrive; it never waits for unit A.
- Without the radio running, `esp_random()` may give the same `bootId` after a reboot. Unit A still sees the reboot: it takes far longer than the 50 ms absence timeout.

`StateSender` turns the current state into a frame when it is due:

- as soon as anything changed (the encoded bytes differ from the last ones sent), but at most every **2 ms** (500 frames/s);
- at least every **10 ms**, even if nothing changed.

A change that reverts before it was sent is not sent. A state that can't be encoded is not sent and is counted; unit A then sees unit B as absent. Worst case ≈ 127 bytes × 500/s ≈ 64 kB/s, within the ~100 kB/s of 1 Mbaud.

Unit A sends a heartbeat every **20 ms** (`HeartbeatSender`), also while its own scanner is stalled: it only says that unit A runs, and which build.

## Presence

A unit counts as present while its last valid frame is less than a timeout old: **50 ms** for unit B as seen by unit A (5 missed STATE frames), **100 ms** for unit A as seen by unit B (5 missed heartbeats). Invalid frames don't count.

## Unit B as seen by unit A

`RemoteInput` takes every valid STATE frame.

- `present(now)`: a valid STATE frame arrived within 50 ms (for the LED's "unit B absent").
- `current(now)`: unit B's state, or **nothing** while unit B is absent or not ready yet. Remote inputs are then neutral; stale data is never returned.
- `session()`: counts up each time unit B's state becomes usable: first appearance, return after an absence, or a reboot (new `bootId`). A reboot counts once, even though the rebooted unit first sends not-ready states. The mapping re-baselines encoder counters, positions and edges when the number changes, so nothing fires by itself.
- `wiringMismatch(now)`, `buildMismatch(now)`: unit B, while present, has other wiring or another build than unit A expects (`RemoteExpectations`: the hash of unit A's copy of `wiring_b.h`, and unit A's own build). Unit A warns (LED: magenta blink, `docs/status_led.md`; console: `MISMATCH` in `link`) and keeps using the data. The warnings end when unit B is gone.
- Counters: invalid states, and lost frames (gaps in seq while unit B stayed present with the same `bootId`; gaps across an absence or a reboot don't count).

Every loop pass, unit A maps `current(now)`, or a default `InputState` (not ready: neutral) while there is none, onto JB (`docs/one_to_one.md`). `last()` and `lastFrameAt()` keep the last valid state for the console, also while unit B is absent.

## Unit A as seen by unit B

`HeartbeatMonitor` takes every valid frame on unit B:

- `present(now)`: a valid heartbeat arrived within 100 ms.
- `buildMismatch(now)`: unit A, while present, runs another build. Unit B warns (LED: magenta blink; console: `MISMATCH` in `link`).
- `invalidHeartbeats()`: valid frames that weren't a valid HEARTBEAT (wrong type or payload).

Latency, unit B input to USB: debounce 0.3 ms + ≤ 1 ms core handover on unit B + ≤ 2 ms send interval + ≈ 1.3 ms on the wire + ≤ 1 ms mapping + ≤ 1 ms USB ≈ 3–7 ms.

## Console

`link` shows the counters on both units and the other unit as this one sees it; `link watch` prints error counters that go up and the other unit's changes. Unit A's `inputs b` shows unit B's last state. `docs/console.md`.

Code (`lib/core`): `input_state.h`, `crc16.*`, `cobs.*`, `link_frame.*` (`encodeFrame`, `FrameReceiver`), `link_messages.*` (`encodeState`, `parseState`, `Heartbeat`), `state_sender.*`, `heartbeat_sender.*`, `link_presence.h`, `remote_input.*`, `heartbeat_monitor.*`, `link_uart_stats.h`, `link_view.*`. `lib/hal`: `link_uart.*` (`LinkUart`, `kLinkBaud`), `link_command.*`. Wiring into each unit: `src/board_a/main.cpp`, `src/board_b/main.cpp`. Tests: `test/test_crc16`, `test_cobs`, `test_link_frame`, `test_link_messages`, `test_state_sender`, `test_heartbeat_sender`, `test_link_presence`, `test_remote_input`, `test_heartbeat_monitor`, `test_link_view`.
