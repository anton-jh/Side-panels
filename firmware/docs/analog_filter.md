# Analog value filter

Turns the readings of one analog channel (pot or joystick axis on the 74HC4051) into a stable value with little lag. This is separate from electrical settling, which is about getting a correct sample (FIRMWARE_PLAN.md §4.3).

## Input

One reading per mux visit (about every 2.4 ms per channel with the scan schedule of FIRMWARE_PLAN.md §4.2), in **millivolts**: the first conversion after the mux switched thrown away, the rest averaged, and the result converted with the ADC calibration. That part is the caller's job. Time is passed in as `Micros`.

## Stages

1. **Median of the last 3 visits.** Removes a single spike completely. A real change comes through one visit later.
2. **One Euro filter.** A low-pass filter whose cutoff rises with the speed of the input. At rest it smooths heavily (no jitter); while the knob moves it smooths lightly (little lag). The time between samples comes from the passed-in times, so the result barely depends on the visit rate (tested at 2.4 ms and 4.8 ms).
3. **Hysteresis.** The published value only changes when the filtered value differs from it by more than **h**. This hides last-bit flicker, so nothing spams HID reports. After any move, the published value can therefore settle up to h away from the input.

The first sample after boot fills the median window, starts the One Euro filter and is published as it is.

| Parameter | Default | Effect |
|---|---|---|
| `oneEuro.minCutoffHz` | 1.0 Hz | Smoothing at rest. Lower = less jitter, more lag on slow moves. |
| `oneEuro.beta` | 0.005 Hz per mV/s | How fast the cutoff rises with speed. Higher = less lag on fast moves, more jitter. |
| `oneEuro.derivativeCutoffHz` | 1.0 Hz | Smoothing of the speed estimate. Rarely needs changing. |
| `hysteresisMv` | 3 mV | About 4 ADC counts. |

The defaults are starting values. Tune them on the real board once the scanner runs at its real rate (M3): first lower `minCutoffHz` until the value is still at rest, then raise `beta` until a fast sweep doesn't lag.

With the defaults: noise of ±5 mV at rest gives a filtered value that spans less than 2 mV peak to peak once settled; a full 0 → 3000 mV sweep in 300 ms lags by less than 60 mV at its end and settles within 1 mV a second later.

## Output

`value()`: the published millivolts (`uint16_t`), nothing before the first sample. Calibration (min / centre / max / deadzones / curve) is applied later, on unit A in the mapping.

## Errors

**Out-of-order samples:** a sample whose time is not later than the previous one is refused and counted, and it stays out of the median window. The scanner's clock only moves forward, so this counter should stay at 0.

Floating point is single precision only (`float`), since the S3's FPU has no double precision. `-Wdouble-promotion` (`docs/build.md`) makes an accidental `double` a build error.

Code: `lib/core/analog_filter.*` (`AnalogFilter`, `AnalogFilterConfig`), `lib/core/one_euro_filter.*` (`OneEuroFilter`, `OneEuroConfig`). Tests: `test/test_analog_filter`, `test/test_one_euro_filter`.
