# Console

Debug console on USB, on both units: `pio device monitor`.

## Behaviour

- One command per line. CR, LF and CRLF all end a line. Tokens are separated by spaces or tabs.
- Backspace/DEL edit the line. Other non-printable bytes are ignored.
- Limits: 96 characters per line, 8 tokens (command + 7 arguments). Longer lines are discarded
  with an error.
- Never blocks. Output goes into a 2 KB ring and is moved to the USB driver each loop pass, only
  as much as the driver takes without waiting (its own buffers are small: 64 B on A, 256 B on B).
- Output is dropped and counted (`console_dropped`) when the ring is full or no PC has the port
  open, so a unit runs the same without USB.
- "Port open" is a check each unit passes to the console, because the two USB serial drivers differ:
  - Unit A (TinyUSB): the DTR line, set exactly while a program holds the port open. `Serial`'s own
    check is not used. It also watches DTR/RTS for esptool's reset sequence, and Windows leaves RTS on
    when a port is closed, so with it every second open of the port showed no output.
  - Unit B (the chip's USB serial/JTAG port): `Serial`'s own check, true while USB is plugged in and
    the PC is reading the port.
- At most 64 received bytes are handled per loop pass.
- Watches: a command such as `raw watch` keeps printing every loop pass until Enter. While a watch
  runs, anything typed is discarded at the next line end, and Enter prints `stopped`. The LF of the
  CRLF that started the watch doesn't stop it.

## Commands

| Command | Shows |
|---|---|
| `help` | all commands |
| `version` | unit (A/B), firmware (commit hash, `-dirty` if built from uncommitted changes, `-dirty?` if git couldn't tell), build time, Arduino core and ESP-IDF versions |
| `stats` | uptime, the console's error counters and the scanner's counters (below) |
| `raw` | raw levels of the shift-register chain; `raw watch` prints every change (below) |
| `analog` | the 4051 channels in mV; `analog watch` prints noise per channel (below) |
| `inputs` | the debounced inputs, encoder counts, rotary positions, filtered analog; `inputs watch` prints every change; on unit A, `inputs b` shows unit B (below) |
| `link` | the link's counters and the other unit; `link watch` prints changes (below) |
| `hid` | unit A only: USB HID status and the reported outputs; sets manual outputs (below) |

## `raw`

The scanner's last chain read, from its snapshot (`docs/shift_chain.md`).

| Command | Does |
|---|---|
| `raw` | the last read: the rows and counters below |
| `raw watch` | the same, then one line per pin change until Enter: `12345 ms  M3 pin 5  1 -> 0` (time of the read, row, J1 pin, old -> new level). Not debounced; snapshots come every 0.8 ms, so a shorter bounce can be missed. |

| Label | Shows |
|---|---|
| `pin` | header: J1 pins 1..8 |
| `M1` … `Mn` | one row per module: levels of J1 pins 1..8 (1 = inactive, 0 = switched to GND), then the byte in hex |
| `end+1`, `end+2` | the two tail bytes clocked past the last module; always `ff` on a correct chain |
| `tail_ok` | `yes` if both tail bytes read `ff` |
| `reads` | chain reads by the scanner since boot |
| `tail_errors` | of those, reads whose tail wasn't `ff` |
| `pin_setup` | GPIO driver calls that failed while setting up the chain pins at boot; should always be 0 |

## `analog`

Each channel's visits from the scanner's snapshots (`docs/analog.md`). A visit is 4 conversions averaged, every 6.4 ms per channel.

| Command | Does |
|---|---|
| `analog` | each channel's last visit, then the status labels |
| `analog watch` | the status labels, then every second a noise table over that second's visits, until Enter |

Anything else prints the usage lines.

| Column | Shows |
|---|---|
| `ch` | 4051 channel |
| `j5` | its J5 terminal pin (8 − channel) |
| `mv` | the last visit (`analog`) |
| `mean`, `min`, `max`, `pp` | over the last second, mV; `pp` = max − min (`analog watch`) |
| `sd` | standard deviation over the last second, mV |
| `n` | visits in that second (about 156) |

| Label | Shows |
|---|---|
| `adc_cali` | `yes`: factory calibration in use; `no`: linear estimate (couldn't set it up) |
| `adc_errors` | failed conversions since boot; should stay 0 |
| `adc_setup` | driver calls that failed while setting up the mux pins, the ADC and its calibration at boot; should always be 0 |

## `inputs`

The unit's `InputState` from the scanner's snapshot: what unit B sends to unit A and what the mapping will use (`docs/scanner.md`).

| Command | Does |
|---|---|
| `inputs` | every field below |
| `inputs watch` | `inputs`, then one line per change until Enter |

| Label | Shows |
|---|---|
| `ready` | `yes` once every debouncer and filter has filled, 50 ms after the first scan |
| `M1` … `Mn` | J1 pins that are active after debouncing, e.g. `1 5 8`; `-` for none |
| `encoder 1` … | cumulative count per encoder in wiring-table order; wraps at ±32768 |
| `rotary 1` … | position 1–12 as on the switch, `?` until one is known |
| `ch 0` … | filtered mV, only for channels marked `Used` in the wiring table |
| `rotary_invalid` | rotary codes that match no position, since boot |
| `encoder_skipped` | encoder samples where both contacts changed at once (a state was missed) |
| `analog_order` | analog samples refused for an out-of-order time; should stay 0 |
| `scan_overruns` | scanner ticks a whole period late or more |

`inputs watch` lines, each starting with the time in ms:

| Line | Means |
|---|---|
| `M3 pin 5 on` / `off` | a pin changed after debouncing. Pins that belong to an encoder or rotary are left out. |
| `encoder 1  12 -> 13` | the count changed |
| `rotary 1  3 -> 4` | the position changed |
| `ch 0  1183 -> 1190 mV` | the filtered value moved past its hysteresis |
| `ready yes` | the unit became ready |
| `rotary_invalid  0 -> 1` | a diagnostic counter went up |

To find an encoder's steps per detent, use `raw watch` on its two pins: count the lines for one click (`docs/encoders.md`).

On unit A, `inputs b` and `inputs b watch` show unit B's last state received over the link the same way, labelled with unit A's copy of unit B's wiring table (`docs/link.md`). A `b_present yes|no` line comes first; before the first state there is just `none`. The watch also prints `b_present yes` / `no` when unit B comes or goes. Unit B's state stays visible while it is absent; only the mapping treats it as neutral.

## `link`

The link's counters on this unit, then the other unit as this unit sees it (`docs/link.md`). Totals since boot.

| Command | Does |
|---|---|
| `link` | the labels below |
| `link watch` | the same, then one timestamped line per change until Enter: an error counter that went up (`12345 ms  rx_crc  3 -> 5`), `b_present yes`/`no`, `b_mismatch yes`/`no`, `b_session  1 -> 2`, `b_invalid`, `b_lost` (on unit B: `a_…`). Totals and rates are left out. |

| Label | Unit | Shows |
|---|---|---|
| `baud` | both | 1000000 |
| `link_setup` | both | failed driver calls at boot; should always be 0 |
| `rx_bytes` | both | bytes received |
| `rx_frames` | both | valid frames received |
| `rx_frames_s` | both | valid frames in the last whole second: on unit A about 100 while unit B's inputs are still, up to 500 while they change; on unit B 50 |
| `rx_cobs`, `rx_crc`, `rx_short`, `rx_long`, `rx_type` | both | dropped frames: bad COBS, bad CRC, too short, too long, unknown type |
| `uart_frame` | both | bytes without a stop bit: wrong baud rate or a bad signal |
| `uart_overflow` | both | the hardware FIFO or the receive ring overflowed: bytes were lost |
| `uart_break` | both | the line was held low for longer than a byte |
| `tx_frames` | both | frames sent |
| `tx_dropped` | both | frames refused because the previous one was still being sent; should stay 0 |
| `b_present` | A | a valid STATE frame within 50 ms |
| `b_age_ms` | A | age of the last valid STATE frame; −1 before the first |
| `b_session` | A | times unit B's state became usable: first appearance, return, reboot |
| `b_boot_id` | A | unit B's boot id; changes when unit B reboots |
| `b_wiring`, `b_build` | A | unit B's wiring hash and build id; while present, `ok` or `MISMATCH` against unit A's copy of `wiring_b.h` and unit A's build |
| `b_invalid` | A | valid frames that weren't a valid STATE |
| `b_lost` | A | frames lost, from gaps in seq while unit B stayed present |
| `b_rotary_invalid`, `b_encoder_skipped`, `b_analog_order`, `b_scan_overruns` | A | unit B's scanner diagnostics, from its last state (as in its `inputs`) |
| `b_link_rx_errors` | A | unit B's receiving errors: its `rx_*` and `uart_*` errors plus `a_invalid`, wrapping at 65536 |
| `a_present` | B | a valid heartbeat within 100 ms |
| `a_age_ms` | B | age of the last valid heartbeat; −1 before the first |
| `a_build` | B | unit A's build id; while present, `ok` or `MISMATCH` against this unit's build |
| `a_invalid` | B | valid frames that weren't a valid HEARTBEAT |
| `states_unencodable` | B | states the sender couldn't encode (never sent); should always be 0 |

Every boot, reset or plug-in of the other unit adds errors here: its boot log arrives mostly as `uart_break` (about 350 per boot), a half-sent frame as an `rx_*` error. Only errors that keep going up while both units run are a problem.

## `hid` (unit A)

The HID outputs come from the 1:1 test mapping of unit A's inputs (`docs/one_to_one.md`). With `hid manual on`, the manual outputs set here are reported instead (`docs/usb_hid.md`).

| Command | Does |
|---|---|
| `hid` | status (below) |
| `hid manual <on\|off>` | `on`: report the manual outputs; `off` (the default): report the 1:1 mapping |
| `hid btn <ja\|jb> <1-128> <on\|off>` | presses or releases a manual joystick button |
| `hid axis <ja\|jb> <x\|y\|z\|rx\|ry\|rz\|slider\|dial> <0-32767>` | sets an axis; 16384 is centre |
| `hid hat <ja\|jb> <direction>` | `up`, `up-right`, `right`, `down-right`, `down`, `down-left`, `left`, `up-left`, `centre` |
| `hid key <usage> <on\|off>` | presses or releases a key: HID usage `0x04`–`0xe7`, hex or decimal (`0x04` = A, `0xe0` = left Ctrl) |
| `hid clear` | manual outputs: everything released, axes centred, hats centred |

`btn`, `axis`, `hat`, `key` and `clear` change the manual outputs whether or not they are being reported. Anything else prints the usage lines. `ja2`/`jb2` work too when enabled.

| Label | Shows |
|---|---|
| `hid_registered` | the HID interface is in the USB configuration; `no` means no HID at all |
| `usb_mounted` | a PC has configured the device |
| `usb_suspended` | the PC has suspended the bus (sleep) |
| `hid_sent` | reports the endpoint accepted |
| `hid_refused` | reports the endpoint refused; they are retried. Should stay 0. |
| `hid_source` | `1:1` or `manual`: what is being reported |
| `ja buttons`, `ja axes`, `ja hat`, … | the reported outputs per joystick; pressed buttons as ranges (`1-8 12`) |
| `keys` | keys held down, as HID usages |

## Error lines

| Line | Meaning |
|---|---|
| `error: line too long` | more than 96 characters; the line was discarded |
| `error: too many arguments` | more than 8 tokens; the line was discarded |
| `error: unknown command: x` | no command named `x` (names are case-sensitive) |

## `stats` counters

| Label | Counts |
|---|---|
| `uptime_s` | seconds since boot |
| `console_dropped` | output bytes dropped: ring full, or no PC connected |
| `console_format` | `printf` calls cut short (over 255 characters) or failed to format |
| `console_too_long` | discarded lines: too long |
| `console_too_many` | discarded lines: too many tokens |
| `console_unknown` | unknown commands |
| `console_rejected` | commands that couldn't be registered (table full or duplicate name); should always be 0 |
| `stats_rejected` | parts that couldn't add lines to `stats` (all slots taken); should always be 0 |
| `scan_started` | `yes` if the scanner task started |
| `scan_ticks` | scanner ticks since boot |
| `scan_rate_hz` | average ticks per second since the first tick; 5000 |
| `scan_overruns` | ticks a whole period late or more; the schedule restarted from then |
| `scan_longest_us` | the longest tick's work since boot, from its start to the end of publishing; must stay well under 200 |
| `scan_recent_us` | the same over the last whole second; 0 in the first second. Compare with `scan_longest_us` to tell a one-off from a regular slow tick. |
| `scan_age_ms` | age of the last snapshot; about 0–1, or −1 before the first one |
| `scan_stalled` | `yes` while no new snapshot came for 50 ms: the inputs are reported as neutral (`docs/scanner.md`) |
| `scan_stalls` | times the scanner stalled since boot; should stay 0 |
| `scan_probe_setup` | failed GPIO setup calls for the AUX0 tick probe at boot; should always be 0 |

## Code

- `lib/core/console_line.*`: line assembly and tokenising.
- `lib/core/command_table.*`: fixed table of commands; each is a member function
  `void(CommandArgs, TextOut&)` of its owner, registered with `add<&Owner::method>(name, help, owner)`.
- `lib/core/console_shell.*`: bytes in → commands run; reports and counts bad lines; runs the watch
  (`ConsoleWatch`) a command started.
- `lib/core/text_out.*`: output interface with `print`/`printf`; `'\n'` ends a line.
- `lib/core/byte_ring.h`: fixed-size byte FIFO (the output ring).
- `lib/hal/console_port.*`: `Serial` without blocking; turns `'\n'` into CRLF.
- `src/board_a/usb_console.*`: unit A's "port open" check; unit B's is in `src/board_b/main.cpp`.
- `lib/hal/console.*`: ties them together and owns `help`, `version` and `stats`. Unit-specific
  commands are added with `Console::add`, more `stats` lines with `Console::addStats`
  (`ConsoleStatsSource`).
- `lib/core/console_args.*`: argument parsers shared by the commands (numbers, `on`/`off`).
- `lib/hal/raw_command.*`: the `raw` command (`docs/shift_chain.md`).
- `lib/hal/analog_command.*`: the `analog` command (`docs/analog.md`).
- `lib/core/inputs_view.*`, `lib/hal/inputs_command.*`: the `inputs` command and the scanner's `stats` lines.
- `lib/core/link_view.*`, `lib/hal/link_command.*`: the `link` command (`docs/link.md`).
- `src/board_a/hid_test_command.*`: the `hid` command.
