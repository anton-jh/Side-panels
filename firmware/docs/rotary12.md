# Rotary switches (7-contact, 12-position)

The 12-position switches with 7 contacts, read in two phases (FIRMWARE_PLAN.md §1.5, §5.3). They rotate infinitely, are make-before-break, and have a very wide wiper.

## Input

One **sample** = the six switch pins from a phase-1 read (pin 1 pulled up) and from a phase-2 read (pin 1 sunk by the transistor). Pins 1..6 are bits 0..5, raw levels (1 = high), not inverted. The caller pairs the latest phase-1 and phase-2 reads and passes in each complete pair (about every 2.4 ms with the scan schedule of FIRMWARE_PLAN.md §4.2).

## Truth table

| Pos | phase 1 (pins 1-6) | phase 2 (pins 1-6) |
|---|---|---|
| 1 | 111110 | 011110 |
| 2 | 111101 | 011101 |
| 3 | 111011 | 011011 |
| 4 | 110111 | 010111 |
| 5 | 101111 | 001111 |
| 6 | 011111 | 011111 |
| 7 | 111111 | 011110 |
| 8 | 111111 | 011101 |
| 9 | 111111 | 011011 |
| 10 | 111111 | 010111 |
| 11 | 111111 | 001111 |
| 12 | 111111 | 011111 |

The code writes this table as text (pin 1 on the left), so it can be compared with this one character by character. Any other combination is an **invalid code**. Positions are 0..11 in code for positions 1..12 on the switch.

## Debouncing

- A new position is accepted once the sample has been identical for the **stable time**. Any change of sample, valid or not, restarts the time.
- A position that is not ±1 (modulo 12) from the current one needs the much longer **jump stable time**.
- The first reading after boot has nothing to be adjacent to, so it uses the short stable time.
- Invalid codes never become a position. The last accepted position is kept.

| Parameter | Default | Plan name | Note |
|---|---|---|---|
| stable | 20 ms | `kRotaryStableTime` | Chatter between two adjacent positions. The Nano bench needed 10 ms; measure on the real board. |
| jump stable | 1000 ms | `kRotaryJumpStableTime` | Must be longer than the slowest turn through the 12 ↔ 1 boundary. |

### What the jump time protects against

- **The 12 ↔ 1 contact state.** Halfway between 12 and 1 the wiper touches only pin 1 and the common, which is exactly the code of position 6. This lasts as long as the knob sits there.
- **Phase mixes.** If the contacts change between the phase-1 and phase-2 read, the halves come from two positions. Two such mixes are valid codes of a third position: phase 1 of 7 + phase 2 of 6 = code of 12, and phase 1 of 12 + phase 2 of 1 = code of 7. A test checks every mix of two neighbouring positions (and of the 12 ↔ 1 contact state with 12 and 1), and these two are the only ones.
- **A real skip** (a fast flick past a position) is still accepted, up to a second late, since the knob then rests at a detent.

### Known limits

- If the knob sits in the 12 ↔ 1 contact state for longer than the jump time, or right at boot for longer than the stable time, position 6 is accepted. The detents make this unlikely.

## Diagnostics

**Invalid codes:** counts how many times an invalid code appeared. A run of the same invalid code counts once. Some are normal while turning (make-before-break transitions). A count that keeps rising with the knob at rest means a wiring fault or noise.

`sample()` gives the last sample, for diagnostics.

Code: `lib/core/rotary12.*` (`Rotary12`, `Rotary12Sample`, `Rotary12Timing`). Tests: `test/test_rotary12`. The Nano bench sketch `bench/rotary12_nano` has its own copy of the table and the same logic, so it can be opened on its own in the Arduino IDE.
