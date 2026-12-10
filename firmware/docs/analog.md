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
- One **visit** per channel: 1 conversion discarded, 4 averaged, then converted to mV with the chip's factory calibration (curve fitting).
- If the calibration can't be set up, mV are a linear estimate (0–4095 → 0–3100 mV) and the console shows `adc_cali no`.
- A failed conversion is left out of the average and counted (`adc_errors`). A visit where all 4 fail reads 0.
- AUX1 (GPIO12, J4) is high during each visit's conversions, for a logic analyzer.
- Measured on unit A: a visit takes about **230 µs** (about 46 µs per oneshot conversion). That is more than one 100 µs scanner tick, so the scanner (M3) can't do a whole visit inside a tick as FIRMWARE_PLAN.md §4.2 assumes.

## Settle time

- In the scanner the ADC runs on the last tick of a slot, 2–3 ticks (200–300 µs) after the channel switch, so settling is covered by the schedule (`docs/scanner.md`).
- The `analog` command switches and converts back to back with a set wait in between (`analog settle`, default 20 µs), to show how much margin the schedule leaves.
- Measured on unit A: readings at 0 µs and 200 µs settle are the same. The discarded first conversion alone is more than enough settling.
- Test for too short a settle: one channel at 3.3 V next to one at GND, in the scanner's channel order (0, 1, 3, 2, 6, 7, 5, 4). The grounded channel's reading rises when settling is too short.

## Who reads the ADC

- Only the `analog` console command for now, on core 0 in `loop()`. The scanner task on core 1 (M3) will be the only reader once it exists.
- Each pass reads all 8 channels in the scanner's order. `analog watch` does one pass per console poll.

## Console

- `analog`: one pass; a row per channel with its mV, then the status labels.
- `analog watch`: the status labels, then once a second a table per channel over that second: mean, min, max, peak-to-peak, standard deviation, number of readings. Enter stops it.
- `analog settle <us>`: 0–1000 µs.
- Labels and columns: `docs/console.md`.

## Code

- `lib/core/analog_stats.*`: noise statistics of one channel over a window.
- `lib/core/analog_view.*`: the `analog` tables.
- `lib/hal/mux_adc.*`: address lines, ADC and calibration.
- `lib/hal/analog_command.*`: the `analog` console command.
