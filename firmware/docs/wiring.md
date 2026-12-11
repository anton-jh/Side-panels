# Wiring tables

What is physically connected to which terminal, per unit: `config/wiring_a.h` and `config/wiring_b.h`. The board builds find them through `-I config` in `platformio.ini`.

This page covers the **scanner part**: what the scanner of that unit decodes. Names for the mapping (buttons, selectors, axes) are not part of the tables yet.

## Terminals

`T(M3, 5)` = module 3, J1 pin 5. Module 1 is the module plugged into the main board (FIRMWARE_PLAN.md §1.2). A module outside 1–12 or a pin outside 1–8 doesn't compile.

In the chain read, a terminal is byte `module − 1`, bit `8 − pin`: J1 pin 1 is D7, shifted out first.

## Scanner part

```cpp
namespace wiring_b {

using namespace terminals;

constexpr EncoderDef kEncoders[] = {
    {T(M3, 1), T(M3, 2)},                           // 4 steps per detent (default)
    {T(M3, 3), T(M3, 4), {StepsPerDetent{2}, true}},  // 2 steps per detent, inverted
};
constexpr RotaryDef kRotaries[] = {
    {{T(M5, 1), T(M5, 2), T(M5, 3), T(M5, 4), T(M5, 5), T(M5, 6)}},  // switch pins 1..6
};

constexpr ScannerWiring kScanner{
    .numModules = 9,
    .encoders = kEncoders,
    .rotaries = kRotaries,
    .analog = {AnalogUse::Used, AnalogUse::Used},  // channels 0, 1; the rest unused
};
static_assert(wiringIsValid(kScanner));

}  // namespace wiring_b
```

| Field | Meaning |
|---|---|
| `numModules` | modules in the chain, 1–12. Too many: the extra modules read as "nothing pressed". Too few: the far modules are ignored. |
| `encoders` | A and B contact terminals, plus steps per detent and invert (`docs/encoders.md`) |
| `rotaries` | the terminals of switch pins 1..6, in that order. Pin 7 goes to GND; pin 1 also goes to a J2 terminal (FIRMWARE_PLAN.md §1.5). |
| `analog` | per 4051 channel: `Used` or `Unused` (the default). Unused channels are not filtered and always read 0, so a floating input can't make unit B send frames all the time. |

Plain buttons and switches need no entry: every chain bit is debounced and sent anyway. `claimedChainBits()` gives the chain bits the encoders and rotaries use, in `InputState.board`'s layout; views and the 1:1 mapping leave those bits out.

## Checks

`static_assert(wiringIsValid(kScanner))` in each wiring file stops the build with an error naming the problem, for example `call to non-constexpr function 'void wiringUsesChainBitTwice()'`. `checkWiring()` returns the same as a `WiringError`:

| `WiringError` | Cause |
|---|---|
| `NoModules` | `numModules` is 0 |
| `TooManyModules` | more than 12 |
| `TooManyEncoders` | more than 32 |
| `TooManyRotaries` | more than 4 (one phase transistor each) |
| `TerminalPastLastModule` | a terminal on a module beyond `numModules` |
| `ChainBitUsedTwice` | the same terminal in two places (two encoders, an encoder and a rotary, or twice in one) |

The tables are compiled into both firmwares: unit B uses `wiring_b.h`, unit A uses `wiring_a.h` and also `wiring_b.h`, to know what to expect from unit B.

## Wiring hash

`wiringHash()` is a 32-bit FNV-1a hash of everything in the scanner part: module count, encoder terminals and settings, rotary terminals in order, analog use. It is sent in every STATE frame (`docs/link.md`). If unit B was not re-flashed after its scanner part changed, unit A sees a different hash and warns.

Code: `lib/core/wiring_types.h`, `config/wiring_*.h`. Tests: `test/test_wiring_types`.
