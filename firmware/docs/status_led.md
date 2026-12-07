# Status LED

The WS2812 RGB LED on the ESP32-S3-Zero (GPIO21). Each colour or pattern has exactly one meaning.

| Pattern | Unit | Meaning |
|---|---|---|
| Red, green, blue, 200 ms each, then off | both | Firmware has booted (LED self-test) |
| Off | both | Running, nothing to report |

Brightness is 40 of 255.

Code: `lib/hal/status_led.*`. The LED is only written when the colour changes.
