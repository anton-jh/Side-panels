# Analog value filter

Turns the readings of one analog channel (pot or joystick axis on the 74HC4051) into a stable value with little lag. This is separate from electrical settling, which is about getting a correct sample (FIRMWARE_PLAN.md §4.3).

## Input

One reading per mux visit (every 6.4 ms per channel, `docs/scanner.md`), in **millivolts**: the slot's 4 conversions averaged and converted with the ADC calibration. That part is the caller's job. Time is passed in as `Micros`.

## Stages

1. **Median of the last 3 visits.** Removes a single spike completely. A real change comes through one visit later.
2. **One Euro filter.** A low-pass filter whose cutoff rises with the speed of the input. At rest it smooths heavily (no jitter); while the knob moves it smooths lightly (little lag). The time between samples comes from the passed-in times, so the result barely depends on the visit rate (tested at 6.4 ms and 12.8 ms).
3. **Hysteresis.** The published value only changes when the filtered value differs from it by more than **h**. This hides last-bit flicker, so nothing spams HID reports. After any move, the published value can therefore settle up to h away from the input.

The first sample after boot fills the median window, starts the One Euro filter and is published as it is.

| Parameter | Default | Effect |
|---|---|---|
| `oneEuro.minCutoffHz` | 1.0 Hz | Smoothing at rest. Lower = less jitter, more lag on slow moves. |
| `oneEuro.beta` | 0.05 Hz per mV/s | How fast the cutoff rises with speed. Higher = less lag on fast moves, more jitter. |
| `oneEuro.derivativeCutoffHz` | 1.0 Hz | Smoothing of the speed estimate. Rarely needs changing. |
| `hysteresisMv` | 3 mV | About 4 ADC counts. |

### Tuning (M3, unit A, 10 k pot on channel 0)

Two recordings of every channel 0 visit (raw mV and the filter's output), replayed on the PC through the filter code with different settings: 150 s at rest, and 150 s of slow, medium and fast turns. The replay matched the board's own output to within 3 mV on all but 22 of 23 580 samples.

- At rest the raw visits vary by 3–7 mV within a second. With every setting tried (`minCutoffHz` 0.5–8 Hz, `beta` 0.005–0.2, h 3 mV) the published value did not move at rest.
- `beta` is what sets the lag. Slow sweep (about 280 mV/s), median / 95th percentile lag: 32 / 46 ms at 0.005, 19 / 32 ms at 0.02, **14 / 26 ms at 0.05**, 13 / 26 ms at 0.1. Above 0.05 the gain is small and the value moves a little more after the knob stops.
- About 13 ms is the floor: the median of 3 holds a change back by one visit (6.4 ms), and a visit averages over a slot.
- `minCutoffHz` made no measurable difference between 0.5 and 4 Hz; h = 2 mV gave a few more changes at rest. Both stay as they were.
- During fast flicks the error peaks at about 170 mV: the knob moves that far between two visits.

In the unit tests, with the defaults and a visit every 6.4 ms: noise of ±3 mV at rest (as measured) gives a One Euro output that spans less than 3.6 mV and a published value that never moves; a full 0 → 3000 mV sweep in 300 ms lags by less than 60 mV at its end and settles within 1 mV a second later.

- Noisier inputs: with white noise of ±5 mV the published value would move by 3 mV now and then (it wouldn't at β 0.005). If a joystick on long wires turns out that noisy, raise its hysteresis rather than lowering β.

## Output

`value()`: the published millivolts (`uint16_t`), nothing before the first sample. Calibration (min / centre / max / deadzones / curve) is applied later, on unit A in the mapping.

## Errors

**Out-of-order samples:** a sample whose time is not later than the previous one is refused and counted, and it stays out of the median window. The scanner's clock only moves forward, so this counter should stay at 0.

Floating point is single precision only (`float`), since the S3's FPU has no double precision. `-Wdouble-promotion` (`docs/build.md`) makes an accidental `double` a build error.

Code: `lib/core/analog_filter.*` (`AnalogFilter`, `AnalogFilterConfig`), `lib/core/one_euro_filter.*` (`OneEuroFilter`, `OneEuroConfig`). Tests: `test/test_analog_filter`, `test/test_one_euro_filter`.
