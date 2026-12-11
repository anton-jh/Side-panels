# Analog inputs (mux and ADC)

How the firmware reads the 74HC4051 and its 8 channels (FIRMWARE_PLAN.md §1.4, §4.3, §5.5).
The value filter that comes after this is in `docs/analog_filter.md`.

## Hardware

- Channel n of the 4051 is J5 pin 8 − n: channel 0 = J5-8, channel 7 = J5-1.
- Address lines: ADDR0 = GPIO3, ADDR1 = GPIO2, ADDR2 = GPIO1. The common output goes to GPIO7 (ADC1 channel 6).
- ADDR2 also drives the four rotary transistors, so switching between channels 0–3 and 4–7 also switches the rotary phase (FIRMWARE_PLAN.md §1.5).
- Each J5 input has a 100 nF cap to GND. With the mux's ~200 Ω on-resistance the 4051 output settles in well under 1 µs after a switch; the cap also smooths cable noise (FIRMWARE_PLAN.md §4.3).
- Pots are fed from `+3V3_EXP`; the ADC has its own reference, so rail noise shows in the readings (FIRMWARE_PLAN.md §1.6).

## ADC

`lib/hal/mux_adc.*`:

- ESP-IDF oneshot driver, 12-bit, 12 dB attenuation. In that range the S3 is only usable up to about 3.1 V, so the top few percent of a pot's travel read as maximum. Per-axis calibration on unit A deals with it.
- `convert()`: one conversion, about **46 µs** (measured on unit A). The scanner runs one per tick.
- One **visit** per channel = the 4 conversions of a scanner slot, averaged by `ScanLoop`, then converted to mV with the chip's factory calibration (curve fitting) by `toMillivolts()` (`docs/scanner.md`).
- If the calibration can't be set up, mV are a linear estimate (0–4095 → 0–3100 mV) and the console shows `adc_cali no`.
- A failed conversion is left out of the average and counted (`adc_errors`). A visit with no good conversion is dropped.
- AUX1 (GPIO12, J4) is high during each conversion, for a logic analyzer.

## Settle time

- The first conversion of a slot comes a whole tick (200 µs) after the channel switch (`docs/scanner.md`).
- Measured on unit A (M2, converting right after a switch): readings with 0 µs and 200 µs between switch and conversion are the same, so a tick is far more than enough.
- Test for crosstalk: one channel at 3.3 V next to one at GND, in the scanner's channel order (0, 1, 3, 2, 6, 7, 5, 4). The grounded channel would read high if settling were too short.

## Who reads the ADC

- Only the scanner task on core 1. The `analog` command shows the visits from its snapshots.

## Console

- `analog`: each channel's last visit in mV, then the status labels.
- `analog watch`: the status labels, then once a second a table per channel over that second's visits (about 156): mean, min, max, peak-to-peak, standard deviation, number of visits. Enter stops it.
- Labels and columns: `docs/console.md`.

## Code

- `lib/core/analog_stats.*`: noise statistics of one channel over a window.
- `lib/core/analog_view.*`: the `analog` tables.
- `lib/hal/mux_adc.*`: address lines, ADC and calibration.
- `lib/hal/analog_command.*`: the `analog` console command.
