# Firmware plan: Board A and Board B

Status: **draft for discussion.** Nothing here is final. Assumptions are marked
**(assumption)**, and the questions that need your input are collected in
[§13 Open questions](#13-open-questions).

---

## 0. Summary

```
            ┌──────────────────────── Board B (optional) ───────────────────────┐
            │  Scanner ──► Input processing ──► InputState ──► Link TX (UART)   │
            │  (shared)     (shared)             (shared)       (shared)        │
            └──────────────────────────────────────────────────────────┬────────┘
                                                        Cat5, ≤2 m, UART │ ▲ heartbeat
            ┌──────────────────────── Board A (always present) ────────▼─┴──────┐
            │  Scanner ──► Input processing ──► InputState(local)               │
            │                                   InputState(remote) ◄── Link RX  │
            │                                          │                        │
            │        System inputs (mode, filter and zero switches)             │
            │                                          ▼                        │
            │        Mode function (mapping) ──► Pulse engine ──► Zero gate     │
            │                                                  ──► HID reporter │──► USB
            └───────────────────────────────────────────────────────────────────┘
```

* **One repo, one codebase, two build targets.** Everything up to and including
  `InputState` and the link protocol is shared. Board A adds USB HID and mapping.
  Board B is "scanner + transmitter" and nothing else.
* **Board B sends its whole state, not change events.** It sends a full snapshot
  of its debounced, decoded state: button bits, rotary-switch positions, analog
  values, and a **cumulative counter per encoder**. A lost or corrupted frame then
  costs nothing, because the next one carries the same values, and "B absent" just
  means "no valid frame for 50 ms". Board A works out up/down steps of multi-position
  switches itself, from the previous vs the new position.
* **The scan loop runs on its own CPU core** at about 10 kHz for the digital
  chain. The 4051 address and the rotary "phase" step in the background, and
  each one is only sampled once it has settled.
* **Mapping is plain C++ code, one class per master mode,** written in
  immediate-mode style: every millisecond the mode computes the whole output
  state from the current inputs. Held outputs are recomputed every time, so a
  button can never get stuck. Anything with timing (pulses, key taps) goes
  through a small pulse engine.

---

## 1. Hardware facts the firmware depends on

Taken from `PCBs/Shared_Main` and `PCBs/Shift_Register_Module` (netlist in the `.kicad_pcb` files).
If the schematic changes, update this section and `hw_pins.h`. The keypad (`PCBs/Right_Keypad`)
is obsolete and not part of the design any more.

### 1.1 ESP32-S3-Zero pin map (same on both boards)

| GPIO | Net | Direction | Use |
|---|---|---|---|
| 1 | `ADDR2` | out | 74HC4051 S2 **and** the rotary-switch phase: drives the bases of all four BC547s through R1 (being changed from 10 k to 4.7 k) with R7 10 k pull-down. High = transistors on = rotary "pin 1" sunk to GND (§1.5). Also on expansion header J4. |
| 2 | `ADDR1` | out | 74HC4051 S1. Also on J4. |
| 3 | `ADDR0` | out | 74HC4051 S0. Also on J4. GPIO3 is a strapping pin, but only for JTAG-source selection when an eFuse is burned, so it is harmless here. |
| 4 | `SR_PL` | out | Parallel load, active low (R9 47 Ω series) |
| 5 | `SR_CP` | out | Shift clock (R10 47 Ω series) |
| 6 | `SR_Q7` | in | Serial data from module 1, the module plugged into the main board |
| 7 | `A` | analog in | 4051 common output. **ADC1_CH6.** ✓ On the S3, GPIO1–10 are ADC1 and GPIO11–20 are ADC2; ADC1 is the right one because ADC2 can't be used while Wi-Fi is on and is generally less convenient. |
| 8–13 | `AUX5`–`AUX0` | — | Expansion header J4 (GPIO8 = AUX5 … GPIO13 = AUX0), unused. Useful as **timing probe pins** while developing (see §10). AUX5–AUX3 (GPIO8–10) are ADC1-capable too, if you ever want more analog inputs. |
| 21 | (on-module) | out | WS2812 RGB LED on the S3-Zero. Use it for status (see §10). |
| 43 | `TX` | out | **UART TX** on both boards. A: via R3 → RJ45 pin 1. B: R2/R3 are fitted crossed ("Cross on board B" silkscreen), so it goes → RJ45 pin 3. |
| 44 | `RX` | in | **UART RX** on both boards. A: via R2 ← RJ45 pin 3. B: crossed, ← RJ45 pin 1. |

Because B's resistors are crossed, **both firmwares use identical UART pins**; nothing is
swapped in software. Use **UART1**, routed to 43/44 through the GPIO matrix (`uart_set_pin`),
so link traffic stays separate from any UART0 debug logging.

### 1.2 Shift register chain order

The digital inputs are on **shift-register modules** (`PCBs/Shift_Register_Module`), one
74HC165 and one 8-pin terminal (J1) per module. Modules plug into each other edge to edge
and extend to the left of the main board:

```
[module N] → … → [module 2] → [module 1] → main board (J3) → MCU
```

Module 1 is the one plugged into the main board; its Q7 is `SR_Q7`. Each module's DS comes
from the next module's Q7 through its J2 "Upstream" socket. A 74HC165 outputs D7 first and
D0 last, and J1 pin 1 is wired to D7. If each byte is read **MSB-first**, a terminal pin maps
cleanly to a bit:

| Byte read | Module | Bit 7 … bit 0 = |
|---|---|---|
| 0 | module 1 | J1 pin 1 … J1 pin 8 |
| 1 | module 2 | J1 pin 1 … J1 pin 8 |
| … | … | … |
| N−1 | module N | J1 pin 1 … J1 pin 8 |

So the scanner clocks **8 × N bits** per read. N is 11 on unit A and 6 on unit B. It is one
constant per board (`kNumModules` in the wiring file), and the scanner, `InputState` and the
link protocol all size themselves from it (with a fixed maximum, see §5.6).

All inputs have pull-ups and switch to GND, so **raw 0 = active**. The scanner inverts
everything so that logical `true` = pressed/closed.

### 1.3 End of the chain

The last module has its DS tied to 3v3 with a jumper in its J2 socket (pin 4 to pin 5). So
any bits clocked past the end of the chain read **1 = inactive**. The main board always has
at least one module, so `SR_Q7` is never left floating.

There is no automatic detection of the chain length. If `kNumModules` is larger than the
real chain, the extra bytes just read as "nothing pressed". If it's smaller, the far modules
are ignored. The `raw` console view (§10) shows the whole chain plus a few extra bytes, which
makes a wrong count easy to spot on the bench.

### 1.4 74HC4051 channel → terminal J5

Channel *n* ↔ **J5 pin (8 − n)**: Y0 = J5-8, Y1 = J5-7, …, Y7 = J5-1.
E is tied to GND, so the mux is always enabled. Each J5 input has a 100 nF cap to GND
(C12–C19), which will be fitted (§4.3). All eight channels are free for pots and joysticks
(the master mode uses toggle switches on the chain, §7.2).

### 1.5 Rotary-switch phase line

There is no separate phase pin: **`ADDR2` (GPIO1) is the phase line** for all four
transistors. All rotary switches switch phase together: phase 1 is ADDR2 low (pin 1 pulled
up, mux addresses 0–3), phase 2 is ADDR2 high (pin 1 sunk, addresses 4–7). The mux scan
visits all 8 addresses anyway, so both phases come for free (§4.2). Extra load on GPIO1:
≈ 0.5 mA base current with R1 = 4.7 k. Wiring per switch: pin 1 → one J2 terminal **and**
one SR input; pins 2–6 → SR inputs; pin 7 → GND. Each switch uses 6 SR inputs, so four
switches use 24 of a board's 64–80.

### 1.6 Hardware observations that matter for the firmware

1. **Boot logs arrive at the other board.** The ESP32 ROM bootloader (and the 2nd-stage
   bootloader) always prints a boot log on GPIO43 at 115200 baud. With R2/R3 crossed on B,
   GPIO43 is the TX pin on both boards, so there is no contention. But each board's
   receiver gets a burst of garbage whenever the other board boots or resets. The link
   framing (COBS + CRC, §6) discards it and resynchronises, so nothing else is needed.
2. **Analog top end.** In the 12 dB attenuation range, the ESP32-S3 ADC is only usable up
   to about **3.1 V**, while the pots swing up to 3.3 V. The top few percent of pot
   travel will read as "max". Firmware handles it with per-axis calibration, where max is
   wherever the reading saturates. Hardware fix if you want it: a resistor of roughly
   680 Ω–1 k in series with the 3V3 end of each pot.
3. **Pots are ratiometric to `+3V3_EXP` (behind polyfuse F2); the ADC is not.** Rail noise
   shows up in the readings. Filtering (§5.5) and calibration take care of it.
   See the brainstorm item in §14 for a fully ratiometric option.
4. The last module's DS is tied high by a jumper (§1.3), so the end of the chain is never
   a floating input.
5. The pull-down on the transistor bases (R7) means the rotary phase is a defined
   "phase 1" while ADDR2 still floats during boot. Good.

---

## 2. Toolchain and repo layout

**✓ Done (M0): PlatformIO (VS Code) with the Arduino-ESP32 core 3.x.** The official
`espressif32 @ 8.0.0` platform (core 3.3.12, pinned; v9 moves to core 4.0), board
`waveshare_esp32_s3_zero`. ESP-IDF APIs (UART driver, `adc_oneshot`, FreeRTOS tasks, TinyUSB)
are still available where the Arduino API is too limited. Details, USB modes per unit,
warning flags and flashing: `docs/build.md`.

Changes from the layout below: the console is shared by both units, so its parts live in
`lib/core` (`console_line`, `command_table`, `console_shell`, `text_out`, `byte_ring`) and `lib/hal` (`console`,
`console_port`, `build_info`), not in `src/board_a`. `scripts/` holds the build scripts. The HID output
types, descriptor and report sender are in `lib/core` so they can be tested (`joystick_outputs`,
`keyboard_outputs`, `hid_outputs` instead of `outputs.h`, `hid_reports`, `hid_report_sender`, `hid_names`);
`src/board_a` has the USB glue (`usb_hid`, `usb_descriptors`, `usb_identity.h`, `usb_stack.h`) and the
`hid` console command (`hid_test_command`). A chain read and its console views are in `lib/core`
(`raw_chain`, `raw_chain_view`); the `raw` command is in `lib/hal` (`raw_command`). Analog noise statistics
and their console views are in `lib/core` (`analog_stats`, `analog_view`); the `analog` command is in
`lib/hal` (`analog_command`). Console argument parsers are in `lib/core` (`console_args`). The scanner
is `lib/hal/scanner_task` (not `scanner`); one tick end to end is `lib/core/scan_loop.h`, its output
`lib/core/scanner_snapshot.h`. The `inputs` view is `lib/core/inputs_view` and `lib/hal/inputs_command`. M4's 1:1 test mapping is
`lib/core/one_to_one_map` (no `mapping/` or `modes/` yet; mode 0 replaces it in M6). The link's console views are in `lib/core`
(`link_view`, `link_uart_stats.h`), its command in `lib/hal` (`link_command`); unit B's view of unit A is
`lib/core/heartbeat_monitor`, unit A's heartbeat timing `lib/core/heartbeat_sender`.

```
firmware/
  platformio.ini            # [env:board_a] [env:board_b] [env:native] (PC unit tests)
  lib/
    core/                   # PURE C++, no ESP32 headers, unit-tested on the PC
      bits.h                #   fixed-size bitset helpers
      scan_time.h           #   ✓ Micros: µs since boot, the time type passed into lib/core
      debounce.h            #   ✓ digital debouncer
      quadrature.*          #   ✓ encoder decoder
      rotary12.*            #   ✓ decoder for the 7-contact rotary switch
      selector.*            #   multi-position switch: up/down from position change (moved to M6, §5.4)
      analog_filter.*       #   ✓ median / 1-euro / hysteresis (oversampling is in hal)
      one_euro_filter.*     #   ✓ One Euro filter
      input_state.h         #   ✓ THE shared data contract (A local, A remote, B)
      crc16.*, cobs.*       #   ✓ link checksum and framing
      link_frame.*          #   ✓ frame encoder and byte-by-byte receiver
      link_messages.*       #   ✓ STATE and HEARTBEAT payloads
      state_sender.*        #   ✓ when B sends (changed / 2 ms / 10 ms)
      heartbeat_sender.*    #   ✓ when A sends its heartbeat (20 ms)
      heartbeat_monitor.*   #   ✓ B's view of A: present, build mismatch
      link_presence.h       #   ✓ present = valid frame within the timeout
      remote_input.*        #   ✓ A's view of B: neutral when absent, session counter
      wiring_types.h        #   ✓ Terminal, EncoderDef, RotaryDef, ScannerWiring, checks, hash (Toggle3Def … with the mapping part)
      scan_schedule.*       #   ✓ when to read, under which mux channel (§4.2)
      input_processor.*     #   ✓ raw reads → debouncers/decoders/filters → InputState
    hal/                    # ESP32-specific, shared by A and B
      hw_pins.h             #   §1.1
      shift_chain.*         #   ✓ 8 × (N + 2)-bit chain read (bit-bang first, SPI later)
      mux_adc.*             #   ✓ address lines, ADC oneshot + calibration
      scanner_task.*        #   ✓ the timed scan task (core 1); one tick is lib/core/scan_loop.h
      link_uart.*           #   ✓ UART1 + framing + statistics
      link_command.*        #   ✓ console `link`
      status_led.*          #   ✓
  src/
    board_a/
      main.cpp
      usb_hid.*             #   ✓ HID interface + report sending (descriptor and sender in lib/core)
      outputs.h             #   Outputs struct (JA, JB, keyboard)
      mapping/              #   Map API, pulse engine, helpers
      modes/                #   one file per master mode
      system_inputs.*       #   master-mode, filter and zero switches
      console.*             #   debug commands over USB CDC
    board_b/
      main.cpp
  config/
    wiring_a.h              # which physical input is what, on board A
    wiring_b.h              # same for board B
  test/                     # native unit tests (Unity or GoogleTest)
```

`build_src_filter` in `platformio.ini` picks `src/board_a` or `src/board_b`. `pio run`
builds **both** firmwares every time, so you can't forget to update B's copy of a
shared change.

**Tip for a C# developer:** keep `lib/core` free of any ESP32 headers and
`#ifdef`s. Then it compiles on your PC, and you can unit-test debouncing, decoding,
mapping helpers and the link protocol at full speed with a debugger, the way you would
in .NET. The ESP32 parts (`hal/`) stay thin.

C++ conventions: no heap allocation after startup, no exceptions, fixed-size arrays
(`std::array`), `constexpr` tables, `enum class`. Think "struct-heavy C# with no GC".

---

## 3. Layers and threads

| Layer | Runs on | Shared? | Rate |
|---|---|---|---|
| Scanner (shift chain, mux, ADC, rotary phase) | **core 1**, dedicated busy-loop task | yes | 10 kHz digital, ~400 Hz per analog channel |
| Input processing (debounce, decoders, filters) | core 1, inline in the scanner | yes | same |
| `InputState` publish | core 1 → core 0 via double buffer | yes | 1 kHz (✓ 1.25 kHz, one spinlocked buffer, §4.2) |
| Link TX (B) / Link RX (A) | core 0 | yes | ≤ 500 Hz + 50 Hz heartbeat |
| Mapping + pulse engine + zero gate | core 0 (A only) | no | 1 kHz |
| USB HID (TinyUSB) | core 0 (A only) | no | 1 kHz (USB full speed, bInterval = 1) |
| Console, LED | core 0, low priority | yes | ~10–50 Hz |

* Core 1 runs a tight loop that polls `esp_timer_get_time()` and never blocks,
  because microsecond scheduling and `vTaskDelay` (1 ms tick) don't mix. Make sure
  the idle-task watchdog isn't watching core 1. In Arduino-ESP32 it normally isn't,
  but verify.
* ✓ Arduino's `loop()` runs on core 0 (`ARDUINO_RUNNING_CORE=0` in `platformio.ini`; the
  board definition's default is 1), so core 1 is free for the scanner.
* **Handover:** the scanner fills `InputState` buffer *n*, then atomically publishes
  index *n*. Readers copy the latest published buffer. It is about 150 bytes, so the
  copy is trivial. A spinlock (`portMUX`) around the copy is fine too.

---

## 4. Scanner (shared)

### 4.1 Shift-chain read

The frequency that matters is the **scan rate, not the clock rate.** Encoders need
the whole chain sampled at about 5–10 kHz (see §5.2). That takes only a **1–4 MHz** shift
clock, so there's no reason to push it to 20+ MHz. A slower clock is kinder to signal
integrity, and with CP and PL bussed through 8–10 modules (about 25–30 cm of trace plus a
header joint per module), that matters.

**✓ Done (bit-bang): `lib/hal/shift_chain.*`, `docs/shift_chain.md`.** Changes from below: the
clock is 2 MHz on a fixed edge timeline (unit A: about 62 µs per read), so a read fits a 200 µs tick with an ADC
conversion (§4.2). Two tail bytes are read past the last module on every read and should be `0xFF`. `SR_Q7` has the internal pull-down, so a missing chain
reads all 0. Checked on both units.

Sequence:

1. `PL` low for ≥ 1 µs (the datasheet needs tens of ns, but 1 µs costs nothing). All inputs are latched.
2. `PL` high; wait ≥ 1 µs.
3. 8 × N times: read `Q7`, then a rising edge on `CP` (the 165 shifts on the rising edge).

**Version 1: bit-bang** with direct register writes (`GPIO.out_w1ts/out_w1tc`). At
about 2 MHz, 80 bits (10 modules) take ~40 µs. Simple, deterministic, easy to look at on a
logic analyzer.

**Version 2 (optional), SPI with DMA, near-zero CPU:** FSPI through the GPIO matrix,
**SPI mode 2** (CPOL = 1, CPHA = 0), one byte per module per transfer.
* Mode 2 samples on the falling edge, half a clock *after* the 165 shifted on the rising
  edge. That gives a full half-period of margin. Mode 0 samples right on the shift edge,
  which usually works but is marginal.
* Trick: use `SR_PL` as a chip-select with **positive polarity** (`SPI_DEVICE_POSITIVE_CS`).
  Between transfers, PL is low, so the chips are continuously loading. When CS goes high
  at the start of a transfer, PL rises, the inputs are latched, and clocking starts.
  The whole read is then done by hardware.

**Signal-integrity knob in firmware:** set the drive strength of `SR_CP` and `SR_PL` to the
weakest setting (`gpio_set_drive_capability(…, GPIO_DRIVE_CAP_0)`). That slows the edges,
which together with the 47 Ω series resistors reduces ringing. Ringing on CP is the main
risk: the HC165 clock input has no Schmitt trigger, so ringing can cause a double shift.
Check CP at the far end (the last module) with a scope or a logic analyzer once, and PL
too: CP and PL sit on adjacent pins all the way down the chain, and a glitch on PL during
shifting reloads the registers.

### 4.2 Scan schedule (address, phase, settle)

**✓ Done (hardware-free part): `lib/core/scan_schedule.*`, `lib/core/input_processor.*`,
`docs/scanner.md`.** The timed task on core 1 stays in hal (M1–M3). Changes from below: the
first poll only starts the clock, so the first read is a whole tick after the mux was set. An
overrun is a tick a whole period late or more; smaller lateness stays on the grid. The channel
sequence continues after an overrun. A rotary pair is the last read before a phase change plus
the first read after it (100 µs apart), so there are two pairs per frame, one every 1.2 ms,
which keeps phase mixes rare. The processor also takes the analog readings and fills
`InputState`; `ready` = 50 ms since the first chain read.

**✓ Done (core-1 task, M3): `lib/core/scan_loop.h`, `lib/hal/scanner_task.*`, `docs/scanner.md`.**
Changes from below, because a oneshot ADC conversion takes about 46 µs (§4.3): the tick is
**200 µs (5 kHz)** and the slot **4 ticks**, with **one conversion per tick**; the slot's 4
conversions are averaged, none thrown away (the first comes a whole tick after the switch).
Each channel is visited every 6.4 ms (≈ 156 Hz), rotary pairs come every 3.2 ms, and a frame is
6.4 ms. The scanner publishes a snapshot (InputState + raw chain + visits + counters) on the
first tick of each slot (1.25 kHz, never on the visit tick) under a `portMUX` spinlock. The task runs at `configMAX_PRIORITIES - 1` so the core's
unpinned USB task stays on core 0. ✓ Stall handling (M4, `lib/core/scanner_watchdog.h`): no new
snapshot for 50 ms of core-0 time → inputs neutral, steady red LED, counted in `stats`.
✓ The scanner's code runs from IRAM (build hook, `docs/build.md`): the S3's 16 KB instruction
cache is shared by both cores, and core 0's HID and console code pushed the scanner out of it. On
unit A with the console busy, the longest tick per second dropped from median 180 µs / max 243 µs
to median 148 µs / max 178 µs. The ADC driver stays in flash (precompiled).

ADDR0–2 drive the 4051, and ADDR2 also sets the rotary phase (§1.5).
After any change, things need time to settle (mux output, cable capacitance, BJT turn-off
storage time, 10 k pull-ups charging cable capacitance). Key idea: **change
address/phase immediately *after* a chain read, so the next read is always settled.**

```
tick period T = 100 µs (10 kHz).   slot = 3 ticks (300 µs).   frame = 8 slots (2.4 ms)

slot i: addr = GRAY[i] = 0,1,3,2,6,7,5,4      (only 1 address line changes per step)
        phase = ADDR2 = (addr >> 2) & 1        (slots 0–3: phase 1, slots 4–7: phase 2)

  tick 0: read chain ─► process      (addr/phase have been stable for ≥ ~60 µs)
  tick 1: read chain ─► process
  tick 2: read chain ─► process
          ADC: 1 dummy conversion + 4 conversions averaged, on channel `addr`
          then: set next addr      ◄── changes only happen here (this also switches the phase)
```

Each read is **tagged** with the `(addr, phase)` it was taken under, and processing
routes the bits:

| Bits | Used from |
|---|---|
| Plain buttons/switches, encoders | **every** read (10 kHz) |
| Rotary-switch pins | reads with `phase` = 1 (addr 0–3) or 2 (addr 4–7), combined into pairs |
| ADC result | belongs to channel `addr` |

Resulting rates: digital 10 kHz, each analog channel ~417 Hz, complete rotary-switch reads (one phase-1 + one phase-2 sample) ~417 Hz. Plenty everywhere,
including for the rotaries' 20 ms stable time. The phase changes only twice per frame
(at 2→6 and 4→0 in the Gray order), so the transistors switch rarely.

**Overruns: skip ahead, never catch up.** If a tick starts late (it took longer than T, or
something blocked the loop), count it as an overrun and restart the schedule from *now*:
`next = now + T`. Don't run the missed ticks back-to-back to catch up. That would read
the chain right after an address/phase change with no gap, so the rotary pins could be
read while the transistors are still switching, which breaks the "always settled" rule
above. Losing the odd tick costs nothing: debouncers count time, not samples (§5.1), and
encoders get ≥ 5 samples per state (§5.2).
(The Nano bench sketch, §10, does exactly this.)

**All of these numbers are starting points and live in one `constexpr` config struct.**
Measure on the real board: toggle `AUX0` at every tick and `AUX1` during ADC conversions,
and look at it with a logic analyzer (§10). Then tune the settle time with the console
command that reports per-channel noise (§10).

### 4.3 Analog settling (electrical)

**✓ Done: `lib/hal/mux_adc.*`, `docs/analog.md`.** The `analog` console command measures noise
and settling with an adjustable settle time. If the ADC calibration can't be set up, mV are a
linear estimate and the console says so. Filter tuning (§5.5) moves to M3, at the real scan rate.
Measured on unit A: a oneshot conversion takes about 46 µs, so M3 spreads a visit's conversions
over the ticks of a slot (§4.2). With the scanner running, `analog` shows the scanner's visits and
the settle-time knob is gone. No extra settle wait is needed: 0 µs reads the same as 200 µs. A 10 k
pot at rest reads with about 0.7 mV standard deviation.

* **The 100 nF caps (C12–C19) will be fitted.** When the mux switches, the 4051 output node
  (a few tens of pF) charges from the 100 nF reservoir through about 200 Ω of mux on-resistance.
  That settles in **well under 1 µs**, so the settle time is dominated by the mux and the ADC
  itself; start with 20 µs and measure (M2). The caps also low-pass the cable noise.
* The cost is a slower response to real movement: time constant = the source's output
  impedance × 100 nF. That's ≤ 0.25 ms for a 10 k pot, ≤ 2.5 ms for a 100 k pot, both far too
  fast to feel. It would only matter for something switched very fast or with a very high
  source impedance (≫ 100 k), which nothing here is.
* **Throw away the first conversion** after switching, then average N.
* Use ESP-IDF `adc_oneshot` + `adc_cali` (curve fitting), not Arduino `analogRead()`.

---

## 5. Input processing (shared)

### 5.1 Digital debouncing

**✓ Done (hardware-free part): `lib/core/debounce.h`, `docs/debounce.md`.** Changes from below:
times are `Micros` (µs since boot, 64-bit, `lib/core/scan_time.h`). One timing per bank for now;
the per-input-class override is not built yet: it needs the input kinds of the wiring table's
mapping part (M6). The first update after boot is taken as the stable state as it is. A change that holds through the lockout is accepted when
the lockout ends.

There is one debouncer per logical bit: 8 per module, so 64–80 per board.
Parameters are **in time, not samples**, so they stay correct if the scan rate is
changed (for example dropping to 5 kHz).

Algorithm ("confirm, then lock out"):

1. If the raw value ≠ the stable value continuously for **`t_confirm`** (default 0.3 ms,
   about 3 samples), accept the change immediately. This rejects single-sample glitches
   such as EMI or a rare double-clock read.
2. After accepting, **freeze** the bit for **`t_lockout`** (default 8 ms). Contact bounce
   during that window is ignored.

So the latency is about 0.3 ms. That is far better than the classic "wait 20 ms after the last
change", and still bounce-proof. You can override the defaults per input class (old
toggle switches may need a longer lockout).

Every plain digital input also has a **kind** in the wiring config: `Momentary` (push
button) or `Toggle` (on-off switch). An on-off-on switch is declared as a `Toggle3` over
two bits. The kind doesn't change debouncing; it tells board A which inputs get re-synced
when the zero switch returns from "zero + re-report" (§7.3.2), which output class they
produce for the filter switches (§7.3.1).

Efficiency: XOR the new raw word with the stable word. Only bits that differ need any
work, which is almost always none.

### 5.2 Encoders (on the shift chain)

**✓ Done (hardware-free part): `lib/core/quadrature.*`, `docs/encoders.md`.** Changes from below:
instead of a fixed full-step table, one rule covers 4, 2 and 1 steps per detent (sum the ±1
steps, count at a detent state: "both contacts open"; with 2 steps also "both closed"; with 1,
every state). Steps per detent other than 1/2/4 don't compile. The `inputs` view (M3) shows
the raw A/B changes per click from the raw bits. A missed state (both contacts changed
between samples) is counted as a diagnostic. **Velocity moved to M6** (§7.4.1): A sees B's encoders only as counters, so
velocity is computed from counters on A, the same way for both units.

* **No time-based debounce.** Use the standard Gray-code state machine, the same idea as
  `src/sketch_dec20a`, but polled instead of interrupt-driven. Use the variant that only
  counts when the encoder arrives at a **detent state** (for example the well-known
  "full-step" table). Bounce then just wiggles between neighbouring states and never
  produces a count.
* Per-encoder config: `stepsPerDetent` and `invert`. Encoders differ in how many
  quadrature state changes happen between two clicks: **4** (one full A/B cycle per
  click, most common, e.g. typical EC11), **2** (half a cycle per click, common on
  higher-detent-count models), or **1**. A wrong value means 2–4 counts per click, or
  a count only every other click. You don't need to know it upfront: the `inputs` console
  view (§10) shows the raw state changes per click on the bench.
* Capacity: up to **32 encoders per board** (2 shift-register bits each). Nothing is
  hard-coded for a particular count; the wiring tables decide.
* Output: an **`int16_t` cumulative counter** (wraps safely). Consumers compute
  `delta = (int16_t)(now - last)`.
* **Is 10 kHz fast enough?** A 24-detent encoder spun hard by hand at about 5 rev/s gives
  480 transitions/s, about 2 ms apart on average and maybe 0.5 ms for the shortest phase.
  10 kHz gives ≥ 5 samples per state. 5 kHz would also work.
* **Velocity** (clicks per second, smoothed) for acceleration is computed on A in the mapping
  (§7.4.1, M6), from the cumulative counters, not in the decoder.

### 5.3 The 7-contact 12-position rotary switch

**✓ Done (hardware-free part): `lib/core/rotary12.*`, `docs/rotary12.md`.** Ported from the bench
sketch. Changes from below: a sample is a `Rotary12Sample {phase1, phase2}` pair instead of a
12-bit code; `kRotaryStableTime`/`kRotaryJumpStableTime` are the fields of `Rotary12Timing`;
the position is `std::optional<uint8_t>` inside `lib/core` (−1 only in `InputState`). Pairing
phase-1/phase-2 reads is in `lib/core/input_processor.*` (§4.2).

For each rotary switch *k*, the scanner keeps the last 6-bit sample from phase 1 (`p1`) and
from phase 2 (`p2`), with pins 1..6 as bits 0..5 and raw levels (1 = high). Whenever a new
pair is complete:

```
code = (p1 << 6) | p2                            // 12 bits
position = LOOKUP[code]  (one of 12 entries, everything else = INVALID)
```

The lookup table is exactly your truth table, so phase 1 and phase 2 are checked against
each other with no special cases:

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

Positions are numbered clockwise; pins keep their own numbering (pin 1 = the contact that
is sunk in phase 2, pin 7 = common to GND). Position 1 connects pin 7 to pin 6, position 2
pin 7 to pin 5, …, position 6 pin 7 to pin 1; positions 7–12 connect pin 6 … pin 2 to pin 1,
and position 12 touches pin 1 alone.

**Write the table in code as text.** The table above has pin 1 on the **left**, but the
samples store pin 1 in **bit 0** (the right end of a binary literal), so typing it as
`0b011111` would silently mirror every code. Use a `constexpr` helper that turns the text
into bits at compile time, so the table in `rotary12.*` is a straight copy of this one:

```cpp
// "pin1 pin2 ... pin6" -> pin 1 in bit 0 ... pin 6 in bit 5
constexpr uint8_t bits(const char* s, uint8_t i = 0) {
  return i == 6 ? 0 : (uint8_t)(((s[i] == '1') ? 1u : 0u) << i) | bits(s, i + 1);
}
{ bits("111110"), bits("011110") },   // position 1
```

**Transitions.** The switches are **make-before-break** with a very wide wiper. While
turning, a reading is either **garbage** (a code that isn't in the table) or **identical to the
position it's moving from or to**, with **one exception at 12 ↔ 1** (point 4 below).
Garbage is simply discarded. So only a **short** debounce is needed between adjacent
positions. It still can't be zero, for four reasons:

1. **Chatter between the two positions.** During a 3→4 turn the reading can go
   3 → 4 → 3 → 4 before it settles. Accepted as-is, that's *up, down, up*: three pulses
   instead of one, and a flickering position button.
2. **Phase mixing.** A decoded code combines a phase-1 sample and a phase-2 sample taken
   about 1 ms apart. If the contacts change between those two samples, the two halves come
   from different positions, and two such mixes happen to be **valid codes of a
   non-adjacent position**:
   * 6 ↔ 7: phase 1 of pos 7 + phase 2 of pos 6 = the code of **pos 12**
   * 12 ↔ 1: phase 1 of pos 12 + phase 2 of pos 1 = the code of **pos 7**

   (All other mixes are garbage or one of the two real positions; this was checked against
   the full truth table.) Such a mix lasts for at most one decode, about 2.4 ms, because the
   next pair is consistent again.
3. **Noise:** an occasional single bad sample.
4. **The 12 ↔ 1 contact state (seen on the bench).** Halfway between 12 and 1 the wiper
   touches pin 1 and the pin-7 common but not yet pin 6. Pin 1 to GND alone is exactly the
   code of **pos 6**. Unlike a phase mix this is a real contact state: it lasts as long as
   the knob sits there, so a slow turn held it for more than 50 ms and registered 6.

So the rotary debouncer works like this:

* A new position is accepted once the decoded code has been **identical for
  `kRotaryStableTime`**: one central constant, default **20 ms**, which is about 8
  consecutive decodes. Any change of code, valid or not, restarts the timer. That removes
  problems 1–3 above. Final value: measure it (below).
* **Non-adjacent jumps:** a jump to a position that isn't ±1 modulo 12 needs a much longer
  stable time, `kRotaryJumpStableTime`, default **1000 ms**. It must be longer than the
  slowest realistic turn through the 12 ↔ 1 boundary (problem 4), which also covers the
  phase-mix artefacts. A real skip (a very fast flick past a position) is still accepted,
  just up to a second late, since the knob then rests at a detent. The **first reading after
  boot** has nothing to be adjacent to and uses the normal `kRotaryStableTime`.
* Invalid codes never become a position. The last accepted position is kept, and the code
  is counted as a diagnostic.
* **Measuring the right value:** the console (§10) has a `rotary` view that logs every
  decoded code with a timestamp while you turn a switch. Turn it slowly and quickly, find the
  longest chatter at a detent, and set `kRotaryStableTime` a bit above it.
* **Bench result so far (Nano sketch, §10):** **10 ms** was enough for every adjacent
  transition, even turned slowly, with the Nano's weaker internal pull-ups (~35 k). The board's
  10 k pull-ups should do at least as well. Keep 20 ms as the default until the real board
  has been measured.

Speed: with 20 ms the switch can be tracked at up to ~40 positions per second, so position
outputs keep up with any realistic turning speed. **Up/down pulses are limited separately by
the pulse engine:** with the central 100 ms on + 100 ms off, one output can only pulse
**5 times per second**. Turning faster than that queues pulses, and beyond the per-output
queue limit (5) they're dropped (§7.5). If 5/s turns out to be too slow for rotary pulses in
practice, the lever is `kPulseOffTime` (the gap). Many games are fine with a shorter gap than
press time, but test per game.

The switches have **no end stops** (infinite rotation), so board A computes the step from
old to new position **modulo 12, shortest way**: `d = ((new - old + 18) % 12) - 6` gives
−6..+5. If positions are skipped, A emits `|d|` pulses in the right direction. That stays
correct as long as fewer than 6 positions are skipped between two accepted readings, which
isn't realistic with a 20 ms stable time.

Capacity: **4 rotary switches per board** (one transistor each). The scanner decodes all
the ones listed in the wiring table.

### 5.4 Selectors: position plus up/down pulses

**Moved to M6.** Selectors are mapping-side (unit A only), and their up/down steps belong with
re-baselining on master-mode change and on B's return, so they are built with the mapping engine.

A **Selector** is a mapping-side abstraction (on board A) for "a switch with more than one
stable position". It gives a mode both the **actual position** and **up/down pulses**. It
needs nothing but a debounced position:

| Source | Positions | Wraps? | Position comes from |
|---|---|---|---|
| Rotary12 (two-phase) | 12 | yes, no end stops | decoded on the board that scans it (§5.3) |
| Toggle3 (on-off-on) | 3 | no | decoded on A from two debounced bits: `10` / `00` / `01` → pos 0/1/2 |
| Toggle (on-off) | 2 | no | one debounced bit |

Up/down is derived on A by comparing the previous and the new position: shortest way
modulo *N* for wrapping switches, plain difference otherwise. One step = one pulse on the
"up" output or the "down" output (helpers in §7.4).

A position diff is enough here, without a step counter like the encoders have. Positions
change at most every ~20 ms, B sends a change within 2 ms, and B re-sends its full state at
least every 10 ms. A lost frame at worst makes A see a 2-step jump, and the shortest-way
diff turns that into 2 pulses in the right direction, so no step is lost. Encoders are different: they can change
faster than frames are sent, so they keep their cumulative counter.

The master-mode toggles are *not* selectors. Only their combined position is used (§7.2).

Possible later sources, using the same interface: coded/BCD rotary switches, other
resistor-ladder switches, zones on an analog axis.

### 5.5 Analog stabilisation (value filtering)

**✓ Done (hardware-free part): `lib/core/analog_filter.*`, `lib/core/one_euro_filter.*`,
`docs/analog_filter.md`.** Changes from below: steps 2–4 are in `lib/core` and work in
millivolts; step 1 and the `adc_cali` conversion of step 5 happen in hal (M2) before the filter,
so the hysteresis is 3 **mV** (about 4 counts), not 3 counts. Floats are single precision only
(`-Wdouble-promotion` added to the strict flags). The One Euro defaults (1 Hz, β 0.005,
1 Hz) were starting values; ✓ tuned in M3 on unit A to β 0.05 (`docs/analog_filter.md`). Out-of-order timestamps are refused and counted.

This is separate from electrical settling (§4.3), which is about getting a *correct* sample.
Here the goal is a *stable, low-latency* value:

1. **Oversample:** discard 1 conversion, average 4 per mux visit.
2. **Median of 3** visits: kills single spikes.
3. **1€ filter** (One-Euro filter): an adaptive low-pass that smooths heavily while the input
   is still (no jitter) and lightly while it moves (low lag). Two parameters, well suited to
   joysticks and pots. A fixed EMA (exponential moving average) is the simpler fallback.
4. **Hysteresis/deadband on the published value:** only change it when it differs by more
   than *h* counts (default 3 of 4095) from the last published value. This kills last-bit
   flicker, so nothing spams HID reports.
5. Publish as **millivolts (`uint16_t`)** using `adc_cali`. Per-axis **calibration**
   (min / centre / max / deadzones / curve) is applied on **A** in the mapping layer,
   so all calibration data lives in one place (NVS on A, editable via the console).

### 5.6 `InputState`: the shared contract

**✓ Done: `lib/core/input_state.h`, `docs/link.md`.** Changes from below: `fwVersion` is replaced
by `buildId` (commit hash + dirty bit, `docs/build.md`), so A warns when B runs another build.
`flags` is a `bool ready` in the struct and one bit on the wire. `board` is
`std::array<uint8_t, kMaxModules>` in chain order (the debouncer's layout), not a `Bits<>`
type. The diagnostics are a struct of five wrapping `uint16_t` totals: invalid rotary codes,
encoder skipped states, analog out-of-order samples, scan overruns, link RX errors. A treats
B's state as unusable until `ready` (`RemoteInput::current()` returns nothing). `wiringHash`
is the hash of the scanner part of the wiring table (§5.7).

```cpp
struct InputState {
    // header
    uint32_t bootId;          // random per boot; lets A detect "B rebooted" → re-baseline
    uint32_t wiringHash;      // hash of wiring_x.h; A warns if B was flashed with old wiring
    uint16_t fwVersion;
    uint8_t  flags;           // READY, …

    // digital (logical: true = active)
    uint8_t  numModules;                     // kNumModules of the scanning board
    Bits<8 * kMaxModules> board;             // debounced shift-register inputs, byte/bit as in §1.2;
                                             // only 8 × numModules bits are sent

    // decoded (only what needs the scanning board's timing; toggles are just bits)
    uint8_t  numEncoders;                    // as configured in the wiring table
    int16_t  encoderCount[32];               // cumulative; only numEncoders are sent
    int8_t   rotaryPos[4];                   // 0..11, -1 = unknown / not fitted

    // analog
    uint16_t analogMv[8];     // filtered, millivolts, 4051 channel order

    // diagnostics (cheap, very useful)
    uint16_t invalidRotaryCodes, scanOverruns;
};
```

`kMaxModules` is a shared compile-time maximum (say 12), so the struct has a fixed size
while the real chain length is still undecided.

`READY` is set once every debouncer and filter has had time to fill (≈ 50 ms after boot).
Until then, A treats the state as not valid yet.

### 5.7 Wiring config (`config/wiring_a.h`, `config/wiring_b.h`)

**✓ Done (scanner part): `lib/core/wiring_types.h`, `config/wiring_*.h`, `docs/wiring.md`.**
Changes from below: the scanner part is one `ScannerWiring` per unit (`kScanner` in namespace
`wiring_a`/`wiring_b`); `EncoderDef` carries a `QuadratureConfig`; analog channels are
`AnalogUse::Used`/`Unused` (unused ones read 0, so a floating input can't make B send all the
time). `M1`…`M12` and `T()` are in namespace `terminals`. Each file checks itself with
`static_assert(wiringIsValid(kScanner))`. `wiringHash` is FNV-1a over the scanner part. The
tables hold bench test parts until the real terminals are known. The mapping part (`ButtonId`,
kinds, `Toggle3Def`, names) comes with M6: M4's 1:1 test mapping doesn't need it.

This is where you describe what is physically connected where. It exists so that the
scanner knows which bits are encoder pairs, rotary switches, etc., and so that mappings can
use names instead of bit numbers.

`T(M3, 5)` means "module 3, terminal J1 pin 5" (module 1 is the one plugged into the main
board, §1.2).

```cpp
// wiring_b.h — example
// Scanner part: needed by board B itself (B decodes these)
constexpr uint8_t     kNumModules  = 9;
constexpr EncoderDef  kEncoders[]  = { { T(M3,1), T(M3,2), StepsPerDetent{4} },
                                       { T(M3,3), T(M3,4), StepsPerDetent{4} } };
constexpr RotaryDef   kRotaries[]  = { { T(M5,1), T(M5,2), T(M5,3),
                                         T(M5,4), T(M5,5), T(M5,6) } };   // pin1..pin6
constexpr AnalogDef   kAnalog[8]   = { {Use::Axis}, {Use::Axis}, {Use::Unused}, … };

// Mapping part: only used by board A
constexpr Toggle3Def  kToggle3[]   = { { T(M4,7), T(M4,8) } };
namespace B {
    constexpr ButtonId   GEAR      = toggle(T(M1,1));        // on-off switch
    constexpr ButtonId   FIRE      = momentary(T(M1,2));     // push button
    constexpr EncoderId  HDG       = encoder(0);
    constexpr SelectorId RADIO     = rotary(0);
    constexpr SelectorId FLAPS     = toggle3(0);
    constexpr AnalogId   THROTTLE  = analog(0);
}
```

Board A compiles **both** wiring files, since it needs B's names for the mappings. Board B
only uses the scanner part of its own file.

* `static_assert`s enforce the board's limits at compile time: ≤ 4 rotaries, ≤ 32 encoders,
  `kNumModules` ≤ `kMaxModules`, no terminal beyond module `kNumModules`, no shift-register bit used twice, rotary pin-1 inputs present, and so on. Adding or
  removing a switch is just a table edit.
* B must be re-flashed only when the **scanner part** of `wiring_b.h` changes (encoders,
  rotaries, analog). The `wiringHash` covers just that part. If you forget to re-flash,
  A shows a warning colour on the LED.

---

## 6. Link protocol (shared)

**✓ Done: `lib/core` link files, `lib/hal/link_uart.*`, both `main.cpp`, `docs/link.md`.** Not yet
checked on the bench (M5). Changes from below: the UART is the ESP-IDF driver, not `HardwareSerial`: no
transmit buffer, one frame at a time into the hardware FIFO, a frame that comes while the previous one is
still going out is dropped whole and counted; line errors come from the driver's events. Unit B stamps
`bootId` (`esp_random()`), `buildId` and `linkRxErrors` into its state on core 0 before sending. the HEARTBEAT payload is just
`buildId` for now (master mode, zero state and LED commands come with M6). B counts A as absent
after 100 ms without a heartbeat. `RemoteInput::session()` counts up on every appearance,
return or reboot of B, and the mapping re-baselines when it changes; "`remote.present = false`"
below is `RemoteInput::current()` returning nothing. Lost frames are counted from `seq` gaps.
An empty frame (`0x00 0x00`) is ignored, not counted. The STATE payload is 45 bytes + 1 per
module + 2 per encoder (≤ 121; 127 on the wire). Latency recomputed in `docs/link.md`: ≈ 3–7 ms.

**Physical:** UART1, 8N1, start at **1 Mbaud**. That's fine for 2 m of twisted pair with
100 Ω source termination, which is what R2/R3 effectively are. The error counters (§10)
will show whether you need to drop to 500 k.

**Framing:** `[COBS-encoded: type | seq | payload | CRC-16]` + `0x00` delimiter.
* COBS (Consistent Overhead Byte Stuffing) guarantees `0x00` only appears as a frame
  delimiter. After any garbage (boot logs, unplugging the cable mid-frame) the receiver
  resynchronises at the next `0x00`.
* A bad CRC or a bad length means the frame is dropped and an error counter goes up. Never act on it.

**B → A: `STATE` frame** = a serialised `InputState`, about 60 bytes plus 2 per encoder
(≤ 125 bytes even with 32 encoders).
* Sent **when anything changed**, but at most every **2 ms** (500 Hz), and **at least
  every 10 ms** (heartbeat). Worst case ≈ 125 bytes × 500/s ≈ 63 kB/s, inside the
  ~100 kB/s that 1 Mbaud carries. (Going to 1 kHz would need 2 Mbaud; not worth it, since
  2 ms is far below anything you can feel.)
* No ACK or retransmit is needed: every frame is the complete truth.

**A → B: `HEARTBEAT` frame,** every 20 ms:
`{ seq, masterMode, zeroActive, ledCommand, requests }`. It lets B show status on its LED
and lets B know whether A is alive. Room for later: "identify" (blink), "send stats",
config push.

**Presence logic on A:**

| Condition | A's view of B |
|---|---|
| No valid frame yet / none for **50 ms** | `remote.present = false`, all remote inputs read as neutral |
| Valid frames resume | `present = true`, **re-baseline** encoder counters, previous positions and edges (no phantom pulses) |
| `bootId` changes | B rebooted: re-baseline |
| `wiringHash` ≠ expected | still use the data, but warn (LED + console) |

Latency, B input to USB: debounce 0.3 ms + ≤ 2 ms link + ≤ 1 ms mapping + ≤ 1 ms USB ≈ **2–5 ms**.

---

## 7. Board A

### 7.1 Main loop on core 0 (1 kHz)

```
every 1 ms:
  local  = scanner.latest()
  remote = link.latest()  (or neutral if absent)
  sys.update(local)                       // master mode, filter switches, zero switch (debounced)
  if mode changed → mode transition (§7.2)
  out.clear(mode.neutrals)                // immediate mode: rebuild every frame; axes start at neutral
  modes[sys.mode]->run(Map{local, remote, prev, out, pulses, sys.filter, now})
                                          // hidden output classes are dropped inside Map (§7.3.1)
  pulses.apply(out, now)                  // OR in the active pulses
  zeroGate.apply(out)                     // §7.3.2: zero / isolated binding; sees `out` as the "logical" state
  hid.send(out)                           // diff against last sent; only changed reports
  prev = {local, remote}
```

### 7.2 Master-mode switches (two on-off-on toggles, on A)

The master mode picks **which mapping** turns physical inputs into logical outputs (HID
buttons, keys, axes). It does nothing else. What gets *reported* (positions, pulses) is
decided separately by the filter switches (§7.3.1), so the filters work the same in every mode.

It is set with **two 3-position (on-off-on) toggle switches**, `MODE_HI` and `MODE_LO`, on
board A's shift-register chain. Each uses two inputs, like any `toggle3` (§5.7), so 4 bits in
all. No analog input is used, so all eight 4051 channels stay free for pots and joysticks.

* Each toggle decodes to 0, 1 or 2 (side 1 / centre / side 2). **Mode = 3 · `MODE_HI` +
  `MODE_LO`**, so **9 modes** (0–8). No up/down pulses, no selector; the only consumer is
  the mode logic.
* Both contacts of one toggle active at once is an invalid reading (broken switch or
  wiring): keep the previous mode and count it as an error (`stats`, red LED flash).
* **Debounce:** the combined mode must be stable ≥ **150 ms** before a change is accepted.
  Flipping a toggle end to end passes through centre, and changing both toggles is never
  quite simultaneous, so this keeps the device from flashing through intermediate modes.

**Mode transition:**
1. Report **everything released**, with axes at the outgoing mode's neutral values, for
   ≥ 30 ms so games see the release.
2. Clear the pulse engine queue and call the new mode's `onEnter()`. **Any state that can't
   be inferred from physical switch positions is reset:** latches, encoder-driven virtual
   axes, long-press timers, and so on. Everything else follows from the switches anyway.
3. **Re-baseline edge detection** so the new mode doesn't fire "pulse on change" for
   switches that were already in position.
4. Run the new mode. Held outputs immediately reflect current switch positions, which
   is what you want.
5. LED colour/blink shows the new mode.

### 7.3 System switches: output filters and the zero switch

These are physical switches on board A, declared in `wiring_a.h` as system inputs. They
never reach the mode functions as ordinary inputs, so a mode can't accidentally map them.
They work the same in every master mode.

#### 7.3.1 Output filter switches

One **on-off switch per output class** decides whether that class is reported:

| Switch | Class | Covers |
|---|---|---|
| `SYS_SHOW_POSITIONS` | `Position` | held outputs that reflect a switch's absolute position: on-off toggles, each position of an on-off-on or rotary switch |
| `SYS_SHOW_PULSES` | `StepPulse` | pulses created from switch changes: on/off pulses of toggles, up/down pulses of on-off-on and rotary switches |
| (always shown) | `Always` | momentary buttons, encoders, axes, anything the mode marks explicitly |

Adding a filter later means one new class plus one row in a small table
(`{ SYS_SHOW_xxx, Class::xxx }`). Nothing else changes.

How the class gets attached, without extra work in the mode code:

* `m.on(input)` returns a small `Signal` value: `{ bool value; ClassMask classes; }`. The
  class comes from the input's kind (§5.1): a `Toggle` gives `Position`, a `Momentary` gives
  `Always`.
* `||`, `&&` and `!` are overloaded and **merge the class masks**. So
  `m.on(A::GEAR) || m.on(A::FIRE)` carries both classes. `Signal` converts to `bool`, so
  `if (m.on(A::SHIFT))` still works.
* Pulse helpers on toggles and selectors are `StepPulse`. `selectorButtons` is `Position`.
  Encoder pulses are `Always`.
* A mode can override the class when needed: `m.hold(out, expr.as(Class::Always))`.

The filter is applied **inside `Map`, per contribution**. A `hold` whose signal has any
hidden class contributes nothing, and a pulse of a hidden class is never queued. Hiding a
class also flushes its pulses that are already queued, so they can't play out after you
switch the filter back on. Because everything is recomputed every frame, toggling a filter
switch takes effect immediately in either direction.

Typical use: when binding in a game's settings screen, hide `StepPulse` to bind toggles by
position, or hide `Position` to bind the up/down pulses of a rotary switch. This works in
every master mode.

The filters only **hide or show** outputs; they never renumber them. Every binding names its
output explicitly (e.g. `JB.btn(40)`), so a button means the same thing whatever the filter
switches are set to, and a binding made in a game with some class hidden stays valid when
it's shown again.

#### 7.3.2 Zero switch (on-off-on, three positions)

**(assumption)** This is a 3-position toggle (`Toggle3`) on A, called `SYS_ZERO`.

| Position | Name | Behaviour |
|---|---|---|
| Centre | normal | Everything is reported. |
| Side 1 | **Zero + re-report** | Everything is zeroed (below). When it returns to centre: held outputs and axes are re-reported, and **on-off / on-off-on toggles replay** the pulse matching their current position (as before). Rotary up/down pulses, encoder and momentary pulses are not replayed. |
| Side 2 | **Isolated binding mode** | Everything is zeroed. Each logical button (or key) that is **pressed and then released while in this mode** produces **one pulse right after its release**. Every other change is ignored: activation only, deactivation only, axis movement. No toggle replay, no up/down replay. |

**"Zeroed"** means: every button and key released, every axis at its neutral value (below),
and the pulse queue flushed. Scanning, debouncing and mapping keep running the whole time,
so their state stays current. Only what reaches USB is gated.

**Isolated binding mode, in detail.** It's a binding helper. In a game's "press a button to
bind" screen, the game should see only clean, separate presses of exactly the logical button
you mean, and none of the noise around it: other toggles changing, a pot being touched, a
held button.

* While in side 2, the full pipeline (mapping → filters → pulse engine) keeps running into a
  **shadow** output that is not sent. The real output stays zeroed, except for the pulses below.
* For each digital logical output (every joystick button **and** keyboard key), the gate
  watches the shadow state. When an output that **went on during this mode** goes **off**
  again (still during this mode), the gate immediately queues **one standard pulse** of that
  output on the real output (`kPulseOnTime` / `kPulseOffTime`, §7.5).
  * It has to wait for the release: only then is it known that this was a complete
    press-and-release.
  * An output that was already on when the mode was entered and is released during it is
    ignored. So is one pressed during the mode and still held when leaving it.
* **Everything else is ignored:** activations without a release (yet), releases without a
  preceding press in this mode, axis movement. No toggle replay and no up/down replay.
* Every press-then-release produces its own pulse. Pressing the same button three times gives
  three pulses, queued per output like any other pulse.
* Pulse-generated activations count like any other. With pulses shown, flicking a toggle mapped
  to "pulse on ON" produces that pulse's button once the pulse has ended. With pulses hidden
  (§7.3.1), it produces nothing, and only a position button would count. That way the filter
  switches choose *what* can be bound.
* On return to centre, pulses that are still queued are **dropped**, and normal reporting
  resumes immediately: current held positions and axes are reported again, with no replay.

**Switch-over details:**
* Going from side 1 to side 2 physically passes through the centre. To stop that from
  counting as "returned to centre", the zero switch uses a longer stable time than normal
  toggles (default 150 ms) before a centre position is accepted.
* Entering or leaving either zero position never changes the master mode or its state.

**Neutral axis values are defined per axis *and* per master mode.** Each mode declares a
neutral for each axis it uses, as `Min`, `Centre`, `Max` or an explicit fraction. The
default is `Centre`. Neutral is used for:
* the zero switch (both sides)
* mode transitions (§7.2)
* axes the mode doesn't write in a frame (`out.clear()` starts every axis at its neutral)
* JB's axes while board B is absent

So the descriptor's axis range (signed or unsigned) no longer matters for zeroing.

### 7.4 Mapping API

Each master mode is a class. As a C# developer you'd recognise it as a small "render"
method that runs every millisecond and declares what the outputs *should be right now*.

**Bindings, not tables.** A mapping is **not** keyed on physical inputs or on logical outputs.
There is no "settings for input X" record and no "source of button Y" record. Each helper
call is **one standalone binding**, like a row in an m:n junction table:

* The same physical input can appear in any number of bindings. A toggle can drive two
  position buttons **and** two pulse buttons; a rotary switch can report its position
  **and** emit up/down pulses like an encoder.
* The same logical output can be fed by any number of bindings, which are OR-ed for buttons.
* Each binding carries its own options (pulse type, output class, curve, deadzone, …).
  Nothing is shared between bindings unless you share it in code.
* Bindings are plain C++ statements, so `if`/`else` on any input switches between whole sets
  of bindings. That covers **sub-modes** inside a master mode with no extra machinery.

```cpp
class FlightSim : public Mode {
    // Virtual-axis state: can't be inferred from switches → member of the mode,
    // reset whenever this master mode is entered.
    RateAxis    yaw   { /*full range per second*/ 0.8f };
    RateAxis    pitchTrim { 0.25f };
    StepAxis    elevTrim  { /*per encoder click*/ 0.01f };
public:
    FlightSim() {
        neutral(JA.axis(Z),  Neutral::Min);       // throttle: zero = idle
        neutral(JA.axis(RZ), Neutral::Centre);    // (Centre is the default anyway)
    }
    const char* name() const override { return "Flight sim"; }
    void onEnter() override { yaw.reset(); pitchTrim.reset(); elevTrim.reset(); }

    void run(Map& m) override {
        // ── Held (level) outputs: "output is ON while condition is true".
        //    Multiple bindings to the same output are OR-ed → many-to-one is natural.
        // JA = board A's joystick, JB = board B's joystick. Any input can go to either.
        m.hold(JA.btn(2),  m.on(A::TRIGGER) || m.on(B::TRIGGER2));   // many → one
        m.hold(JA.btn(3),  m.on(A::MASTER_ARM));                     // one → many …
        m.hold(KEY(F1),    m.on(A::MASTER_ARM));                     // … as many as you like

        // ── One on-off toggle, four independent bindings (your example 1)
        m.hold(JA.btn(1),  m.off(A::LIGHTS));          // physical position 1 → logical 1 [Position]
        m.hold(JA.btn(2),  m.on (A::LIGHTS));          // physical position 2 → logical 2 [Position]
        m.pulseOnPress  (A::LIGHTS, JA.btn(3));        // 1 → 2 → pulse logical 3        [StepPulse]
        m.pulseOnRelease(A::LIGHTS, JA.btn(4));        // 2 → 1 → pulse logical 4        [StepPulse]

        // ── One rotary switch: absolute position AND encoder-like pulses (example 2)
        m.selectorButtons(B::RADIO, JB.btn(20));             // pos 1..12 → hold btn 20..31 [Position]
        m.selectorPulses (B::RADIO, JB.btn(40), JB.btn(41)); // step up / step down        [StepPulse]
        m.selectorButtons(A::FLAPS, JA.btn(50));             // 3-pos toggle → 3 buttons
        m.selectorPulses (A::FLAPS, KEY(F7), KEY(F6));

        // ── Chords and shift layers are just code
        Signal shift = m.on(A::SHIFT);   // Signal = bool + output class (§7.3.1)
        m.hold(JA.btn(5),  !shift && m.on(A::BTN7));
        m.hold(JA.btn(6),   shift && m.on(A::BTN7));
        m.hold(JA.btn(7),  m.on(A::BTN8) && m.on(A::BTN9));          // chord
        m.pulseOnChange(A::PITOT, KEY(H));                          // any flip → tap H
        m.tapOnPress   (A::SAVE,  KEY(LCTRL, S));                   // key combo

        // ── Encoders
        m.encoderPulses(B::HDG, JB.btn(1), JB.btn(2));       // CW → btn 1, CCW → btn 2

        // ── Axes, three ways (§7.4.1)
        // Sub-mode: a physical switch decides what stick X does. Just an `if`.
        if (m.on(A::STICK_DIRECT)) {
            m.axis(JA.axis(X), m.analog(A::STICK_X).cal().deadzone(0.03f));   // 1. direct
        } else {
            yaw.integrate(m, m.analog(A::STICK_X).cal().deadzone(0.05f).curve(2.0f));
                                                                  // 2. integral of an axis:
        }                                                         //    more deflection = faster
        m.axis(JA.axis(RY), yaw.value());       // reported in both sub-modes; keeps its value
                                                // while not being driven
        pitchTrim.integrate(m, A::TRIM_UP, A::TRIM_DOWN);         // 3. integral of buttons
        m.axis(JA.axis(RX), pitchTrim.value());
        elevTrim.step(m.delta(B::TRIM));                          // (encoder clicks → steps)
        m.axis(JA.axis(RZ), elevTrim.value());

        m.axis(JA.axis(Z),  m.analog(A::THROTTLE).cal().curve(1.5f));
        m.hold(JA.btn(60),  m.analog(A::THROTTLE).cal() < 0.05f);   // axis → button

        // ── B absent is just data
        if (!m.remotePresent()) { /* e.g. fall back to local alternatives */ }
    }
};

Mode* const kModes[12] = { &oneToOne, &flightSim, &spaceSim, … };   // all hand-written
```

Semantics, kept intentionally simple:

* **Buttons and keys:** OR of every binding that holds them, plus any active pulse.
* **Axes:** last writer wins. A debug build warns if an axis is written twice in one frame.
  Use explicit helpers when combining is intended: `m.axisMax(…)`, `m.axisSum(…)`,
  `splitAxis(…)` (one pot → two half-axes), `mergeAxes(…)` (two toe brakes → one rudder).
  An axis no binding writes in a frame sits at its neutral value.
* `m.on(x)`, `m.off(x)`, `m.pressed(x)` (rising edge this frame), `m.released(x)`,
  `m.delta(enc)`, `m.position(sel)`, `m.stepDelta(sel)`: inputs from absent B read as
  off / 0 / unknown.
* Edge helpers compare against the previous frame, so they need no state in the mode.
  Stateful helpers (`RateAxis`, `StepAxis`, `Latch`, `LongPress`, `DoubleTap`) are members of
  the mode class and are reset in `onEnter()`, because their state can't be inferred from the
  physical switches.
* Every helper tags what it writes with an output class (§7.3.1), so the filter switches
  work on any mode with no extra code. Virtual axes are `Always`.
* No helper assumes anything about the other bindings. That is why sub-modes, layers and
  "one input, many meanings" are just ordinary control flow.

#### 7.4.1 Logical axes: direct, integral of an axis, integral of buttons

| Way | Helper | State | Behaviour |
|---|---|---|---|
| 1. Direct | `m.axis(out, m.analog(in).cal()…)` | none | Logical axis = calibrated physical axis, with optional deadzone, curve, invert, range. |
| 2. Integral of a physical axis | `RateAxis::integrate(m, signal)` | value | Each frame: `value += rate(signal) × maxSpeed × dt`, clamped to the axis range. A deadzone around the centre means "stick at rest = axis stays put". A curve gives fine control near centre and fast movement at full deflection. |
| 3. Integral of buttons | `RateAxis::integrate(m, upInput, downInput)` | value | Same integrator, rate = +1 / −1 / 0 from two buttons (both = 0). Optional ramp: speed grows the longer a button is held. |
| (Steps) | `StepAxis::step(m, enc)` | value | Step per encoder click. With **acceleration** enabled per binding, the step grows with spin speed: slow turning gives fine steps, a fast spin covers the range quickly. Spin speed (velocity) is computed here from the cumulative counter and the frame time, so local and remote encoders behave the same. Pulse outputs are not accelerated, since they're capped at 5/s anyway (§7.5). |

* `maxSpeed` is in "full range per second", so `0.5` means "2 s from end to end at full
  deflection". `dt` comes from `Map`, so the speed doesn't depend on the loop rate.
* **The state is scoped to the master mode.** The objects are members of the mode class, so
  each mode has its own. They are reset to the axis's neutral value whenever the master mode
  is entered (§7.2). Changing a sub-mode switch *inside* a mode does **not** reset them. In
  the example, `yaw` keeps its value while stick X is in direct mode.
* Each virtual axis is integrated at most **once per frame**. A debug build warns if the same
  object is integrated twice, which would double its speed.
* While the zero switch is active, mapping keeps running, so a virtual axis keeps moving if its
  stick or buttons are moved; only the report is zeroed. On return the current value is
  reported.

**No generic or automatic mode.** Every master mode is a hand-written mapping, including a
1:1-style first mode if you want one. Each mode decides which switches are reported as what,
and it's up to the mode to fit in the available buttons.

* Button numbers are checked at **compile time**: `JA.btn(n)` is `consteval`, so `JA.btn(129)`
  doesn't build.
* A debug build can report per mode which buttons are bound more than once from *different*
  inputs. That's often intended (many → one) but sometimes a typo; it's a warning, not an error.
* If a mode really needs more than 128 buttons for one unit, see the optional second
  controller for that side in §7.6.

### 7.5 Pulse engine

Games poll input once per frame, often at 30–60 Hz, and sometimes only react to presses
longer than one or two frames. A 1 ms pulse is invisible to them. So:

* Pulse timing is defined **centrally** in one place: `kPulseOnTime` = **100 ms** (minimum;
  some games miss even 50 ms pulses) and `kPulseOffTime` = **100 ms** (the gap before the
  same output can pulse again). A mode can lengthen them if a game needs more, but never
  go below the minimum.
* That limits one output to **5 pulses per second**. Turn an encoder faster than that and
  pulses queue up. A **queue limit per output** (default 5) stops a fast spin from building
  a multi-second backlog that keeps "turning" after you stop. Overflowing pulses are dropped.
* Key combos: press modifiers → wait about 10 ms → key → release in reverse order. Some
  games miss the modifier otherwise.
* If an output is both held and pulsed in the same frame, the hold wins (OR). That's
  documented behaviour, not a bug.

### 7.6 USB HID

**✓ Done (hardware-free part and USB glue): `lib/core/hid_*`, `joystick_outputs.*`, `keyboard_outputs.*`,
`src/board_a/usb_*`, `docs/usb_hid.md`.** Outputs come from the 1:1 test mapping (M4,
`docs/one_to_one.md`), or from the console `hid` command with `hid manual on`. Changes from below: one hat per joystick, in its own byte (so all 128
buttons stay); keyboard is 6KRO; axes are 0–32767 in 16-bit fields; report IDs 1 = JA, 2 = JB, 3 = JA2,
4 = JB2, 5 = keyboard, collections in that order. USB identity: `1209:0001`, "Side Panel" by "anton-jh",
fixed serial number `1`. All joysticks show the same name: DirectInput uses one name per VID/PID, so
separate names aren't possible. The Arduino USB library is not used (its `SendReport` waits for the host):
the interface is registered with the core's TinyUSB hooks and reports go to `tud_hid_n_report()` directly.
Reports are sent from `loop()` for now; the 1 kHz loop of §7.1 comes with M6. Every report is also resent
unchanged at least every 10 ms: Windows only gives a newly opened joystick the reports sent after that, so
a game started with a switch held on would otherwise not see it. Tried on a loose S3-Zero: Windows shows
both joysticks and the keyboard, and buttons, axes and hat arrive.

Windows and DirectInput-style games. Composite USB device:

| Interface / collection | Content |
|---|---|
| Joystick **JA** (board A) | 128 buttons, 8 axes × 16 bit (X Y Z Rx Ry Rz Slider Dial). About 33 bytes per report. |
| Joystick **JB** (board B) | same |
| Keyboard | modifiers + 6KRO or an NKRO bitmap |
| CDC serial | debug console (§10) |

JA and JB are separate top-level collections, so Windows shows two game controllers. 8
axes per joystick (the DirectInput maximum) covers A's 7 free analog channels and B's 8.

**JB is always in the descriptor, even when B is absent.** It just reports neutral. If it
disappeared and came back, Windows would see a different device, and games could lose or
reorder their bindings.

✓ Each joystick has one 8-way hat switch (POV), in its own byte.

**Optional second controller, per side** (JA2 and/or JB2), for when a unit's bindings really
don't fit in 128 buttons. Two independent compile-time constants, both **1** by default:

```cpp
constexpr int kControllersA = 1;   // set to 2 to add JA2
constexpr int kControllersB = 1;   // set to 2 to add JB2
```

Changing one adds that controller to the USB descriptor; mappings then just use
`JA2.btn(n)` / `JB2.btn(n)`. One thing to know: after the change, Windows sees a new
controller and games may re-detect or re-order controllers, so **expect to redo some in-game
bindings** the first time you flip it. The extra controller is always present once enabled
(neutral when unused), for the same reason JB is.

Important gotchas:
* **Freeze the descriptor and VID/PID early.** Games store bindings per device identity,
  and Windows caches the descriptor. Changing the layout later can wipe or scramble your
  bindings. If you must change it, bump the PID or `bcdDevice` deliberately.
* `joy.cpl` (Windows "Game Controllers") only displays 32 buttons. Use a better tester
  to verify all 128.
* Send a report when it changed (and all of them once after USB mount/resume), and every report
  at least every 10 ms. Reports use one endpoint at 1 kHz, sent round-robin when several are due.
* A **must not wait for USB** (no `while(!Serial)`). It has to run normally when B is
  powering it while you program B.
* Flashing A once TinyUSB HID is running: either Arduino's "1200-baud touch" on the CDC port,
  or hold **BOOT** while plugging in the USB. Keep the latter in mind for when firmware crashes.

---

## 8. Board B

**✓ Done: `src/board_b/main.cpp`, `docs/link.md`.** Changes from below: nothing is sent before the scanner's
first snapshot or while it is stalled; the LED shows the link (§10).

`main.cpp` is roughly 30 lines:

```cpp
setup(): pins, status LED, UART1 (TX = 43, RX = 44, same as A), start scanner on core 1
loop():  state = scanner.latest()
         if changed or 10 ms elapsed: link.send(STATE, state)
         link.poll()  → heartbeat from A → LED shows link status / mode colour
         console.poll() (USB CDC, for when B is plugged in for programming)
```

B never waits for A and works the same whether or not A is listening.

---

## 9. Startup, absence and failure handling

| Situation | Behaviour |
|---|---|
| Boot (both boards) | `READY` only after ~50 ms of scanning. Edges, counters and positions are **baselined** from the first valid state, so nothing fires at power-up. |
| B absent at boot / unplugged / rebooted | Remote inputs neutral; outputs driven by them release; re-baseline when B returns (§6). |
| Chain shorter than `kNumModules` (module missing, or the DS jumper on the wrong module) | The missing bytes read as "nothing pressed" (§1.3). Not detected automatically; the `raw` view shows it. |
| USB not connected on A | Everything runs; HID sending is skipped. |
| Scanner overrun (a tick took > T) | Count it and restart the schedule from now, without catching up (§4.2); shows up in the console. Frequent overruns are a sign to move to SPI or drop to 5 kHz. |
| Scanner stalls (watchdog) | ✓ No new snapshot for 50 ms: the unit's inputs count as neutral (A's outputs go neutral), steady red LED, `stats` counts it. ✓ B sends no STATE frames while stalled, so A sees B as absent. |
| Wiring hash mismatch | Warn, keep working. |

---

## 10. Debug tooling (do this early, it pays for itself)

* **USB CDC console** on both boards (on A it is part of the composite device):
  * `raw`: live view of the raw chain bits, one row per module (M1…MN), plus two extra bytes past the end that should always read `0xFF`; `raw watch` prints each change (✓, `docs/console.md`)
  * `inputs`: debounced named inputs, encoder counts, selector positions (✓ debounced pins, encoders, rotaries, analog, diagnostics, `inputs watch`; names come with the mapping, selectors with M6)
  * `rotary`: every decoded rotary code (phase 1 + phase 2) with a timestamp while turning, to measure chatter and tune `kRotaryStableTime`
  * `analog`: per-channel mV, noise (min/max/stddev over 1 s), with the settle time adjustable live (✓, `docs/console.md`)
  * `link`: frames/s, CRC errors, COBS errors, last-seen, B's bootId/wiringHash (✓ plus line errors, B's diagnostics on A, A's build on B, `link watch`; `inputs b` on A shows B's state; `docs/console.md`)
  * `stats`: scan rate, overruns, invalid rotary codes (✓ scan rate, overruns, longest tick, snapshot age; invalid rotary codes are in `inputs`)
  * `hid` (A): USB HID status and the reported outputs; manual outputs set by hand (✓, `docs/console.md`)
  * `ident`: prints the name of any input that changes, so you can find which wire is which
  * `cal`: interactive axis calibration, stored in NVS
  * `mode`: current mode, plus forcing a mode without turning the switch
* **Bench sketch for rotary switches:** `firmware/bench/rotary12_nano` reads one rotary
  switch on an Arduino Nano, using this plan's scan schedule (§4.2) and decoder/debouncer
  (§5.3), and prints positions; with `LOG_CODES 1` it also prints every raw code with a
  timestamp, like the `rotary` view. Use it to check a new switch type, or a new truth table,
  before the boards exist. It found the 12 ↔ 1 contact state (§5.3).
* **Timing probe pins:** AUX0 toggles every scan tick, AUX1 is high during ADC, AUX2 during
  chain reads. Get a cheap 8-channel USB logic analyzer + PulseView (sigrok). For a first
  PCB it is the single most useful tool you can own.
* **Status LED** (WS2812 on GPIO21), `docs/status_led.md`:
  * Both: red, green, blue (200 ms each) at boot = firmware booted (self-test). ✓ M0
  * Both: steady red = scanner stalled, inputs neutral. ✓ M4
  * ✓ Both: amber blink = the other unit is absent; magenta blink = the other unit runs another build (A: or B has other wiring); steady green = link OK. M5
  * A: colour = master mode (replaces A's green); red flash = errors; white = zeroed, white blink = isolated binding mode.

---

## 11. Testing strategy

* **Native unit tests** (`pio test -e native`) for all of `lib/core`: debouncer edge cases,
  quadrature tables including bounce sequences, the rotary-12 decoder including long
  make-before-break transitions (garbage and wrong-but-valid codes), the bench-found
  rotary cases (pin 1 + pin 7 held for several hundred ms between 12 and 1 must **not**
  become position 6; a real 2-step skip is accepted after `kRotaryJumpStableTime`; the first
  reading after boot is accepted after the short `kRotaryStableTime`), selector up/down with
  wrap-around and skipped positions, the 1€ filter, COBS/CRC round-trip and garbage resync,
  and mapping helpers (pulse engine timing, edge baselining on mode change, toggle re-sync
  on zero release, isolated binding mode pulsing only complete press-and-release cycles, filter classes through `||`/`&&`).
* **Record and replay:** a console command dumps the tagged raw scan stream to a file.
  Feed it to the native build to reproduce a real-world glitch on the PC, under a debugger.
* **Bench checklist per board:** every terminal pin toggles exactly its bit (`ident`),
  the bytes past the last module read `0xFF`, all 8 analog channels respond, all rotary positions
  decode in both directions, link survives cable pull/re-plug and B reset.

---

## 12. Milestones

| # | Goal | Done when |
|---|---|---|
| M0 ✓ | Toolchain, both envs + native tests build, LED blinks, console works | `pio run` builds A and B. Console: `help`, `version`, `stats` (`docs/console.md`). Not yet run on hardware. |
| M1 ✓ | Shift chain driver | `raw` shows correct bits for every terminal of every module; bytes past the end read `0xFF`; CP and PL checked on a logic analyzer at the last module. ✓ Driver and `raw`/`raw watch` done (§4.1, `docs/shift_chain.md`). Both units (A: 11 modules, B: 6): every terminal checked with `raw watch`, tail reads `0xFF`. ✓ Logic analyzer at unit A's last module (24 MHz): 104 CP pulses per read, PL low for about 1 µs before them and steady high during them, no glitches on CP or PL, timings as expected. |
| M2 ✓ | Mux + ADC | `analog` shows all channels; settle time and noise measured, defaults chosen. ✓ Driver and `analog` done (§4.3, `docs/analog.md`). Checked on unit A: a 10 k pot follows on two channels, a grounded channel reads ≤ 1 mV, no settle wait needed, a visit takes about 230 µs (M3 must rework the ADC part of the schedule). Filter tuning moved to M3. |
| M3 ✓ | Scanner schedule + all decoders (debounce, encoders, rotary, filters) | unit tests green; `inputs` correct on the bench at full scan rate. ✓ Debounce, encoder and rotary decoders, the analog filter, the scan schedule, the input processor and the scanner part of the wiring tables done and tested (§4.2, §5.1–5.3, §5.5, §5.7). ✓ Core-1 task, snapshot handover and `inputs`/`inputs watch` done (§4.2, `docs/scanner.md`). ✓ Bench check on unit A: 5000 ticks/s, 0 overruns, 0 tail errors at 2 MHz (M11 included), 0 ADC errors, USB still mounted; the bench encoder gives 4 steps per click and counts ±1 per click; the rotary steps through all 12 positions both ways (`rotary_invalid` about 180 after many turns: transition garbage, as expected); buttons good. The longest tick since boot is about 247 µs, set once in the first seconds; after that the longest tick per second was 160–167 µs. Profiling showed the chain read at 88 µs (its waits started after each slow GPIO access) and the slowest ticks where a visit and a publish coincided. ✓ Fixed with a fixed edge timeline (chain read 62 µs) and publishing on the first tick of a slot: longest tick per second 136–143 µs, 0 overruns, 0 tail errors. ✓ Unit B (6 modules, nothing wired): 5000 ticks/s, longest tick per second 95 µs (about 195 µs once at start-up), 0 overruns, 0 tail errors, 0 ADC errors. ✓ Filter tuned from recordings replayed on the PC: β 0.005 → 0.05, slow-sweep lag 32 → 14 ms (median), still at rest, feels good by hand in `inputs watch` (`docs/analog_filter.md`). Selectors moved to M6. |
| M4 ✓ | USB HID on A with a simple hand-written 1:1 test mode, local inputs only | all inputs visible in a joystick tester. ✓ Descriptor, reports, sender, USB glue and the `hid` console command done and tested (§7.6), and checked on a loose S3-Zero. ✓ 1:1 test mapping done and tested (`lib/core/one_to_one_map.*`, `docs/one_to_one.md`): a standalone mapping of unit A's local inputs, not a master mode and not through the mapping engine (that's M6; mode 0 replaces it). Chain terminals → JA buttons by terminal, analog → JA axes, rotary positions → JB buttons, encoder counts → JB axes (stateless, 1024 per click); `hid manual on\|off` switches to the console's outputs. ✓ Scanner stall handling (§4.2, §9). ✓ Bench check on unit A: every input shows in a joystick tester (terminals on JA buttons, encoder on JB X, rotary on JB 1–12, pot on JA X; state back after re-plug); `stats`: 5000 ticks/s, 0 overruns, not stalled; `hid_refused` 0. With the mapping running on core 0, the longest tick per second is 146–160 µs with the console idle and up to about 190 µs while the console prints (M3: 136–143 µs), still 0 overruns. |
| M5 ✓ | Link | B's inputs appear on A; unplug/replug/reset of B behave as in §9; error counters ≈ 0 at the chosen baud. ✓ Hardware-free part done and tested (`docs/link.md`). ✓ UART driver (1 Mbaud), both units wired up, `link`/`link watch` and `inputs b`, LED patterns; the 1:1 test mapping now puts unit A on JA and unit B on JB (`docs/one_to_one.md`). ✓ Bench check: B's terminals on JB in a joystick tester; Cat5 pulled and B reset: `b_present no` at once, JB neutral, amber blink, back with a new session about 50 ms after B's first frame; A reset: B blinks amber, then green. Each boot gives the other unit about 350 `uart_break` (its 115200-baud boot log) and at most one `rx_cobs`. 15-minute soak: 95 448 frames, no other error, `b_lost` 0, `b_link_rx_errors` 0, no reset. Longest tick per second: unit A 133–152 µs (was 132–143), unit B 95–96 µs (unchanged), 0 overruns. Logic analyzer check of the line skipped: the counters showed a clean link. |
| M6 | Mapping API, pulse engine, master-mode, filter and zero switches, selectors, encoder velocity | first real game profile works end-to-end |
| M7 | Polish | calibration in NVS, LED codes, more profiles, optional SPI/DMA chain read |

---

## 13. Decisions and open questions

### Decided

* **Link wiring:** R2/R3 are crossed on board B. Same UART pins in both firmwares, no
  boot-time contention (§1.1, §1.6).
* **Rotary switches:** make-before-break. Transition
  readings are either garbage or one of the two adjacent positions, so a short
  `kRotaryStableTime` (default 20 ms, measured on the bench) is enough. Non-adjacent jumps
  need ~1 s, because halfway between 12 and 1 the contacts give the real code of
  position 6; this also blocks the phase-mix artefacts (§5.3). No end stops.
* **Multi-position switches:** B sends positions only. A derives up/down from the previous
  vs the new position. Encoders keep cumulative counters (§5.4, §6).
* **Master mode:** two on-off-on toggles, 3 × 3 = 9 modes, position only (§7.2).
* **Pulses:** central minimum of 100 ms on / 100 ms off (§7.5).
* **HID:** one joystick per unit (JA, JB) with 128 buttons, 8 axes and one hat each, plus a 6KRO
  keyboard. USB identity `1209:0001`, "Side Panel" by "anton-jh"; all joysticks share that name (§7.6).
* **Master mode vs filters:** the master mode only picks the mapping. On-off **filter
  switches** (show positions, show up/down pulses, more later) decide what gets reported, in
  every mode (§7.2, §7.3.1). Encoder pulses are always reported and have no filter.
* **No generic/automatic mode:** all master modes are hand-written. Each mode decides what is
  reported as what and makes it fit in 128 buttons per unit; an optional second controller can be
  enabled per side with one constant (`kControllersA`/`kControllersB`, default 1) (§7.4, §7.6).
* **Virtual axes while zeroed** keep integrating; only the report is zeroed (§7.4.1).
* **Zero switch (on-off-on):** side 1 = zero + re-report, with toggle pulse replay. Side 2 =
  isolated binding mode: everything zeroed, and each logical button or key that is pressed and
  then released in this mode gives one pulse right after the release. Pulse-generated
  presses count too. Nothing else, no replay. Pulses still queued when it returns to centre
  are dropped (§7.3.2).
* **Neutral axis values** are defined per axis and per master mode (§7.3.2).
* **Mode state:** anything that can't be inferred from physical switch positions is reset
  on mode change (§7.2).
* **Bindings are standalone** (m:n, like a junction table), not keyed on physical inputs or
  logical outputs. One switch can report its position *and* emit up/down pulses, with options
  set per binding. Sub-modes are plain `if`s in the mode (§7.4).
* **Logical axes** can be driven directly by a physical axis, as the integral of a physical
  axis, or as the integral of buttons (plus encoder steps). The integrator state is per master
  mode and is reset on mode change (§7.4.1).
* **Encoder acceleration:** yes, for encoders driving virtual axes; configured per binding (§7.4.1).
* **Mapping changes** are made in code and flashed; no runtime configuration (§14 keeps the
  idea parked).
* **Master-mode toggles** are on A's shift-register chain (4 bits); all 8 analog channels
  are free (§7.2).
* **Rotary phase shares ADDR2** (GPIO1; ADDR0 is GPIO3, so the traces don't cross). PL = GPIO4,
  CP = GPIO5, Q7 = GPIO6, analog = GPIO7 = ADC1_CH6. GPIO8–13 are AUX5–AUX0 on the expansion
  header J4 (§1.1, §1.5).
* **Digital inputs on shift-register modules:** one 74HC165 per module, chained edge to edge
  off the main board's J3. The last module's DS is tied high with a jumper. The module count
  (8–10) is not decided yet, so it's the `kNumModules` constant per board (§1.2, §1.3).
* **Keypad:** obsolete, dropped from the design.
* **Joystick vs pot** doesn't need deciding yet: the firmware treats all analog channels the
  same until a mode maps them (§5.5).
* **Analog input caps** (100 nF) will be fitted (§4.3).
* **USB power:** assume the S3-Zero has **no** diode between USB and its 5V pin. Firmware can't
  change that, so it's a working rule: **never have both boards on USB while the Cat5 is
  plugged in.** Programming B with only B on USB (powering A over the Cat5) is fine. If you
  ever want both on USB at once for debugging, use a "data-only" patch cable with just the
  two +5V wires (pins 4 and 7) cut; the GND wires can stay.
* **Link:** UART1 at 1 Mbaud through the ESP-IDF driver (§6). LED on both units: amber blink = other
  unit absent, magenta blink = mismatch, green = link OK (§10).
* **1:1 test mapping (M4/M5):** one unit per joystick, same layout: terminals, then 12 buttons per
  rotary, then 4 stepping buttons per encoder; analog channels on the axes.
* **Current hardware:** A has 3 rotaries, the two mode toggles and 1 encoder. B has 1 rotary and a
  few encoders. Counts will change, so everything comes from the wiring tables, with
  compile-time checks against the board's limits (4 rotaries, 32 encoders, 8 bits per module,
  `kMaxModules` modules, 128 buttons).

### Still open

None right now.

---

## 14. Brainstorm: later ideas

* **Encoder → mouse wheel / mouse axis** outputs (consumer of the same `delta`).
* **Long-press / double-tap / hold-to-repeat** helpers (one button, several functions).
* **Toggle-vs-game desync fix:** besides the zero switch's toggle re-sync, a separate "resync" gesture for games
  that only offer "toggle X" commands.
* **Per-mode pulse timing presets** ("this game needs 150 ms presses"), on top of the central 100 ms minimum.
* **Ratiometric analog:** feed `+3V3_EXP` through a 2:1 divider into a spare 4051 channel and
  divide pot readings by it. This cancels rail noise and the polyfuse drop. It would be a hardware
  change; only worth it if the noise turns out to be a problem.
* **Config over USB from a PC app** (C# :-) ): a JSON mapping uploaded to NVS and
  interpreted by a small rule engine, instead of compiled C++. It's much more work. Only
  worth it if re-flashing becomes annoying; the compiled approach is more flexible and debuggable.
* **Firmware update of B through A** (A forwards an image over the link, B writes it with
  `esp_ota`). It is a firmware-level feature, since B's ROM bootloader isn't reachable through
  the link wiring. Nice-to-have only.
* **Outputs on AUX0–AUX5:** status LEDs on the panel, or I²C for a small display showing the current mode.
* **Virtual detents on axes** (e.g. throttle idle/cutoff gates reported as buttons).
