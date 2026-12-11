# Status LED

The WS2812 RGB LED on the ESP32-S3-Zero (GPIO21). Each colour or pattern has exactly one meaning.

| Pattern | Unit | Meaning |
|---|---|---|
| Red, green, blue, 200 ms each, then off | both | Firmware has booted (LED self-test) |
| Steady red | both | Scanner stalled: the unit's inputs are reported as neutral (`docs/scanner.md`) |
| Magenta blink, 250 ms on / 250 ms off | both | The other unit runs another build; on unit A also: unit B was flashed with other wiring than unit A's copy of `wiring_b.h`. Its data is still used (`docs/link.md`). |
| Amber blink, 500 ms on / 500 ms off | both | The other unit is absent: on unit A no valid STATE frame for 50 ms, on unit B no heartbeat for 100 ms |
| Steady green | both | Link OK: the other unit is there and runs the same firmware |

Higher rows win. The self-test plays first, whatever else is going on. The caller passes the whole status (`LedStatus`) on every pass, so the LED never shows an old state. Each unit picks the link pattern (`LinkLed`) in its `main.cpp`.

Brightness is 40 of 255.

Code: `lib/hal/status_led.*`. The LED is only written when the colour changes.
