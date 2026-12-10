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

## Commands

| Command | Shows |
|---|---|
| `help` | all commands |
| `version` | unit (A/B), firmware (commit hash, `-dirty` if built from uncommitted changes, `-dirty?` if git couldn't tell), build time, Arduino core and ESP-IDF versions |
| `stats` | uptime and the console's error counters (below) |
| `hid` | unit A only: USB HID status and the test outputs; sets test outputs (below) |

## `hid` (unit A)

Until a mode maps the inputs, the HID outputs are set by hand here (`docs/usb_hid.md`).

| Command | Does |
|---|---|
| `hid` | status (below) |
| `hid btn <ja\|jb> <1-128> <on\|off>` | presses or releases a joystick button |
| `hid axis <ja\|jb> <x\|y\|z\|rx\|ry\|rz\|slider\|dial> <0-32767>` | sets an axis; 16384 is centre |
| `hid hat <ja\|jb> <direction>` | `up`, `up-right`, `right`, `down-right`, `down`, `down-left`, `left`, `up-left`, `centre` |
| `hid key <usage> <on\|off>` | presses or releases a key: HID usage `0x04`–`0xe7`, hex or decimal (`0x04` = A, `0xe0` = left Ctrl) |
| `hid clear` | everything released, axes centred, hats centred |

Anything else prints the usage lines. `ja2`/`jb2` work too when enabled.

| Label | Shows |
|---|---|
| `hid_registered` | the HID interface is in the USB configuration; `no` means no HID at all |
| `usb_mounted` | a PC has configured the device |
| `usb_suspended` | the PC has suspended the bus (sleep) |
| `hid_sent` | reports the endpoint accepted |
| `hid_refused` | reports the endpoint refused; they are retried. Should stay 0. |
| `ja buttons`, `ja axes`, `ja hat`, … | the test outputs per joystick; pressed buttons as ranges (`1-8 12`) |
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

## Code

- `lib/core/console_line.*`: line assembly and tokenising.
- `lib/core/command_table.*`: fixed table of commands; each is a member function
  `void(CommandArgs, TextOut&)` of its owner, registered with `add<&Owner::method>(name, help, owner)`.
- `lib/core/console_shell.*`: bytes in → commands run; reports and counts bad lines.
- `lib/core/text_out.*`: output interface with `print`/`printf`; `'\n'` ends a line.
- `lib/core/byte_ring.h`: fixed-size byte FIFO (the output ring).
- `lib/hal/console_port.*`: `Serial` without blocking; turns `'\n'` into CRLF.
- `src/board_a/usb_console.*`: unit A's "port open" check; unit B's is in `src/board_b/main.cpp`.
- `lib/hal/console.*`: ties them together and owns `help`, `version` and `stats`. Unit-specific
  commands are added with `Console::add`.
- `src/board_a/hid_test_command.*`: the `hid` command.
