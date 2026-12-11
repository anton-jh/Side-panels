# Build, test and flash

## Toolchain

| Part | Version / source |
|---|---|
| PlatformIO Core | 6.2 (`~/.platformio/penv`, shared with the VS Code extension) |
| Platform | `espressif32 @ 8.0.0` (official), pinned. Arduino-ESP32 core 3.3.12, ESP-IDF 5.5. v9 moves to core 4.0. |
| Board | `waveshare_esp32_s3_zero` (4 MB flash, PSRAM not enabled) |
| Host compiler for tests | MinGW-w64 GCC (WinLibs, `winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT`), must be on `PATH` |
| Test framework | Unity (installed by PlatformIO, no `lib_deps`) |

No libraries in `lib_deps`. The status LED uses the core's `rgbLedWrite`.

## Environments (`platformio.ini`)

| Env | Builds | USB |
|---|---|---|
| `board_a` | `src/board_a` + `lib/core` + `lib/hal` | TinyUSB (`ARDUINO_USB_MODE=0`), needed for the HID composite device. `Serial` is TinyUSB CDC. |
| `board_b` | `src/board_b` + `lib/core` + `lib/hal` | The chip's built-in USB serial/JTAG port (board default). |
| `native` | `lib/core` + `test/` on the PC | — |

Both ESP32 envs set `ARDUINO_RUNNING_CORE=0` (the board default is 1): Arduino's `loop()` runs
on core 0, and core 1 is kept for the scanner (FIRMWARE_PLAN.md §3).

`pio run` builds `board_a` and `board_b` (the default envs). `pio test -e native` runs the unit tests.

Language level is GNU C++20 everywhere (the framework compiles with `-std=gnu++2a`; `native` uses
`-std=gnu++20`).

## Warnings

Our own code (`src/`, `lib/`, `test/`) builds with the `[strict] flags` from `platformio.ini`:
`-Wall -Wextra -Werror` plus a list of specific flags. The Arduino framework adds specific
`-Wno-...` flags (unused parameter, sign compare, `-Wno-error=unused-variable`, …), and in GCC a
specific flag beats a group flag like `-Wextra`, so the list re-enables them one by one.

- `src/` and `test/`: `build_src_flags = ${strict.flags}`.
- `lib/core`, `lib/hal`: `library.json` runs `scripts/lib_build.py`, which runs `scripts/strict_warnings.py` (appends the same list) and `scripts/iram_sections.py` (below).
- The framework and third-party code keep their own flags.
- `-Wdouble-promotion`: the S3's FPU does single precision only, so an accidental `double`
  (a literal without `f`, a `float` passed to `printf`) would be slow software math. With
  `-Werror` it is a build error.

## Scanner code in IRAM

The scanner on core 1 runs from IRAM, not from flash through the instruction cache. The S3's instruction cache is 16 KB and shared by both cores; core 0's USB and console code push the scanner's code out of it, and its ticks get up to 35 µs longer (`docs/scanner.md`).

- `scripts/iram_sections.py` (ESP32 builds only): after each source in its `IRAM_SOURCES` list compiles, it renames the object's `.text*` and `.literal*` sections to `.iram1.*` with the toolchain's `objcopy`. The core's linker script puts `.iram1.*` in IRAM. Literals move with the code because Xtensa's `l32r` only reaches backwards from the code.
- The list is everything the scanner task runs. A source that moves or is added to the scanner goes in the list.
- It calls SCons' own `AddPostAction`: PlatformIO's version delays actions on files that don't exist yet (every object in a clean build) and only runs them for the project's environment, never a library's.
- `scripts/check_iram.py` (post-script, ESP32 envs) checks the linked ELF: `ScanLoop::poll`, `ScannerTask::loop`, `ScanSchedule::poll`, `InputProcessor::onChainRead`, `ShiftChain::read` and `MuxAdc::convert` must lie in `.iram0.text`. It catches a function linked from a copy in flash code, or a source missing from the list.
- The ESP-IDF ADC driver (`adc_oneshot_read`, `adc_cali_raw_to_voltage`) ships precompiled and stays in flash.
- Cost: about 5.5 KB more IRAM (unit A: 70.9 KB of IRAM code).

| Build error | Meaning |
|---|---|
| `iram_sections: listed sources not found: …` | a file in `IRAM_SOURCES` was renamed or deleted |
| `iram_sections: nothing to move in …` | a listed object has no code sections |
| `check_iram: … not in IRAM` | a key scanner function was linked from flash: add its source to `IRAM_SOURCES` |
| `check_iram: … not found` | a key function was renamed: update `MUST_BE_IN_IRAM` |

To look at the placement by hand: `xtensa-esp32s3-elf-nm -C .pio/build/board_a/firmware.elf | grep ScanSchedule` (in the toolchain's `bin`). IRAM addresses start with `0x403`, flash code with `0x42`.

## Version stamp

`scripts/git_version.py` (pre-script, ESP32 envs) writes `build_info_generated.h` into the build
directory: the short commit hash, `-dirty` if anything under `firmware/` is uncommitted, and the
build time. Only `lib/hal/build_info.cpp` includes it. The console `version` command shows it.

It also writes the **build id**: the first 7 hex digits of the commit as a number, with bit 31
set for a dirty build, or when git couldn't tell (`-dirty?`); 0 without git. Both units send it over the link, so unit A can warn
when unit B runs a different build (`docs/link.md`).

## Flashing

Always ask before flashing, and mind the power rule in the root `CLAUDE.md`: never have both
boards on USB while the Cat5 is connected.

```
pio run -e board_a -t upload
pio run -e board_b -t upload
pio device monitor
```

- **Board A:** the upload does a 1200-baud touch on the console port. The firmware reboots into
  the ROM bootloader, which appears as a different COM port; PlatformIO waits for it. If the
  firmware has crashed and the console port is gone, hold **BOOT** while plugging in USB, then upload.
- **Board B:** the built-in USB serial/JTAG port resets the chip for upload by itself, even when the
  firmware has crashed.

The monitor settings (115200, local echo, send on Enter, LF) are in `platformio.ini`.
