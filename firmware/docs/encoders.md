# Encoders (quadrature decoder)

Rotary encoders turned by hand, two shift-register bits each (A and B). They are polled at the scan rate with no time-based debounce.

## Decoding

The two contacts step through four states, one contact changing at a time:

| State | A | B |
|---|---|---|
| 0 (detent) | open | open |
| 1 | closed | open |
| 2 | closed | closed |
| 3 | open | closed |

- Each sample moves the state by +1 or −1, and those steps are summed.
- When the encoder arrives at a detent state, the sum divided by **steps per detent** is added to the counter, and the sum is reset.
- Contact bounce only moves back and forth between two neighbouring states, so it never arrives at a detent with a net step and never counts.
- The detent state is "both contacts open", where EC11-style encoders rest. With 2 steps per detent, "both closed" is a detent too; with 1, every state is.
- The first sample after boot only sets the state. If the encoder is not at a detent then, the first click may be lost.

| Setting | Values | Note |
|---|---|---|
| steps per detent | 4, 2 or 1 | 4 = one full A/B cycle per click (typical EC11). Any other value doesn't compile. A wrong value gives 2–4 counts per click, or a count only every other click. To find it, run `raw watch` and turn one click: each contact change is a line, so 4 lines = 4 steps. |
| invert | yes/no | Clockwise is "A closes first". If an encoder counts the wrong way, set invert. |

## Output

- An `int16_t` **cumulative counter** that wraps (32767 + 1 = −32768).
- Consumers compute `delta = int16_t(now - last)`. That is correct across the wrap as long as fewer than 32768 clicks happen between two reads.

## Errors

**Skipped states:** a sample where both contacts changed means a state was missed between two samples. Its direction is unknown, so the steps summed so far are dropped as well. It is counted. That click may be lost; a click is never counted the wrong way, even with a wiring fault that keeps skipping states and never reaches a detent. At the scanner's 5 kHz an encoder spun hard by hand still gets 2 or more samples per state (FIRMWARE_PLAN.md §5.2), so this counter should stay at 0.

Velocity for encoder acceleration is not computed here. It belongs to the mapping on unit A (FIRMWARE_PLAN.md §7.4.1), from the counters, so it works the same for unit B's encoders.

Code: `lib/core/quadrature.*` (`QuadratureDecoder`, `QuadratureConfig`, `StepsPerDetent`). Tests: `test/test_quadrature`.
