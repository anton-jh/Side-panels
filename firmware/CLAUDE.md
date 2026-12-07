# Firmware conventions

These rules override default behaviour. They apply to everything under `firmware/`.

## Project stage

- `FIRMWARE_PLAN.md` is the plan, not the documentation. When code implements part of it, mark that section in the plan as done, and note anything that changed from the plan.
- Documentation is written with the code, in `firmware/docs/`, one page per feature. A change to a feature, a decision or a known issue updates its page in the same change. The pages describe the code as it is now, never its history.
- Calibration is stored in NVS (the ESP32's non-volatile key-value storage in flash). When its layout changes, old data is not migrated: it is detected (version tag), defaults are used, and the console says calibration must be re-run.
- Break the link protocol freely. A and B are always built from the same commit. No versioning shims or compatibility code.

## Priorities

- Correctness and stability > consistency > readability > performance. Correctness and stability carry by far the most weight.
- Exception: in the hot paths (the scanner on core 1, the 1 kHz loop on core 0, USB report sending, link RX/TX), timing ranks right after correctness. Design these paths for timing from the start: no blocking, no heap, bounded work per tick.
- Elsewhere, optimise only when a real cost has been measured (console `stats`, logic analyzer).

## Workflow

- Plan every non-trivial task before writing code, and wait for a go-ahead. This applies even when the request reads like a spec or starts with "Plan:".
  - Trivial, unambiguous edits can just be done.
- Write plans as terse bullets, one fact each, grouped under short phase headings. No paragraphs. Open questions go only in a short list at the end.
- Number every question to the user (1., 2., ...), in plans and anywhere else, so answers can refer to them by number.
- Plans include the refactoring and cleanup the change calls for (see "Changing existing code"), even if that grows the change.
- Never add a library (`lib_deps`), change the platform or core version, or change build flags in `platformio.ini` without asking first. Propose it in the plan.
- When unsure mid-task (an ambiguous requirement, or a design choice the plan doesn't cover), stop and ask. Never guess.

## Subagents and task chips

- Use subagents for big, self-contained, read-heavy work where only the conclusion matters: broad searches, reviewing a large diff, independent parts that can run in parallel.
- Keep work in the main session when it needs back-and-forth with the user, builds on context already gathered, or is a quick lookup.
- Tell a subagent exactly what to return (terse findings with `file:line` references), not raw file contents.
- Never copy rules from this file into task chip prompts. The new session loads this file itself. Give only task-specific context.

## Definition of done

A change is done only when all of these hold:

- Both firmwares build with zero warnings in our own code: `pio run` (board_a and board_b). Our code builds with `-Wall -Wextra -Werror`; warnings from the Arduino core and third-party libraries don't count. Fix existing warnings too, not just new ones.
- Native tests build and the relevant ones pass: `pio test -e native`.
- Flashing a board (`pio run -t upload`) always needs the user's go-ahead first, every time.
  - Why: of the USB/Cat5 power rule in the root `CLAUDE.md`, and which board is plugged in is only known to the user.
- The summary lists what to check on the bench: which console view, which inputs to move, what to look for on the logic analyzer.
- The full diff has been re-read against this file.

## Git

- Commit straight to `main`. Never create a branch unless asked.
- Commit after each task once it meets the definition of done.
- Never push unless explicitly asked.
- Commit messages: imperative subject line, then a few terse bullets. No prose paragraphs.

## Architecture

### Boundaries

- `lib/core` is pure C++: no ESP32, Arduino or FreeRTOS headers and no `#ifdef`s. It compiles and is tested on the PC.
- `lib/hal` stays thin: it moves bits and numbers between the hardware and `lib/core`, and holds no decoding or mapping logic.
- Code shared between A and B never checks which board it runs on. Board differences come from `config/wiring_*.h` and `src/board_*`.
- `InputState` is the single shared contract between the scanner, the link and the mapping. A local, A remote and B all use the same type.
- IDs that cross module boundaries (`ButtonId`, `EncoderId`, `SelectorId`, `AnalogId`, module and channel numbers) are small wrapper structs or `enum class`, so one can't be passed where another is expected. They cost nothing at runtime. Plain integers are fine for local loop indices.
- Prefer `const`/`constexpr` data. Structs with state change only through their own functions.

### Modes and mapping

- Master modes only declare bindings and compute. The shared mapping engine (pulse engine, filter switches, zero gate, baselining) applies the result the same way in every mode.
- A mode never works around the engine. If a mode needs something the engine can't express, raise it in the plan.

### Link and absence

- When B is absent or its frames stop, remote inputs are neutral. Never keep reporting stale data from B.
- Every frame carries full state (positions, cumulative encoder counters), never deltas, so a lost or repeated frame does no harm.

## Correctness and stability

- Output is deterministic: the same input stream and timestamps give the same reports. Never depend on timing that isn't passed in explicitly.
- Data shared between core 0 and core 1 goes only through the defined handover (double buffer or `portMUX`). No other state is shared between the cores.
- Errors are never swallowed. Every detected failure (CRC/COBS error, invalid rotary code, scanner overrun, NVS failure) bumps a counter shown in the console, and the LED shows it where the plan says so.
- Broken invariants:
  - at compile time wherever possible: `static_assert` (wiring tables against board limits, table sizes);
  - at runtime: count it, drive the affected outputs to neutral, show the LED error, and keep running. Never reboot on purpose.
- Trust types internally. Validate only at the edges: link frames, raw chain bits, ADC readings, console input, NVS contents.
- NVS writes: validate first, write with one commit, and treat missing or corrupt data as "use defaults" (logged on the console).

## Code rules

### Design

- Get behaviour from structure, not logic: prefer derived state and a single source of truth over flags and manual sync.
  - Why: flags and manual refreshes cause "doesn't update until something else changes" bugs.
  - Example: up/down pulses are derived from the previous vs the new position, not tracked separately.
- Write readable and maintainable code, not clever code.
- No heap allocation after startup, no exceptions, no RTTI. Fixed-size arrays (`std::array`), `constexpr` tables, `enum class`.

### Tasks and time

- `lib/core` never reads the clock. The current time is passed in, so tests control time.
- FreeRTOS tasks are created only at startup and live for the whole runtime. No tasks started on the fly.
- Nothing on core 1 blocks or calls `delay`/`vTaskDelay`.

### Files and size

- A file (header + source pair) holds one main type, plus at most a few very small supporting types.
- Group by feature, as in the plan's repo layout, not by kind.
- One responsibility per class. Split a very large class where it helps readability, even when it is all one concern.

### Comments and line endings

- Keep comments to a minimum. Use descriptive names instead of comment essays.
- Do explain hardware facts and timing numbers the code depends on, with a pointer to the docs page or plan section.
- A comment only describes what the code does now, never what it used to do or how it got here.
- On the user's Windows PC: use CRLF line endings. Correct any wrong line endings you find.
  - Elsewhere (cloud sessions on Linux): write LF. The repository stores LF (`firmware/.gitattributes`), and Git converts to CRLF on the Windows checkout.

### Changing existing code

- Keep a high standard in all new code and in old code you touch. Do not assume existing code is good.
- Don't be afraid to overhaul or refactor a system when extending or modifying it. Reshape it so the new feature fits naturally, rather than bolting it onto a design that wasn't built for it.
  - Prefer the refactor over special cases, flags or parallel code paths.
- Never leave two ways of doing the same thing. When a change introduces a better pattern, migrate every existing use of the old one in the same change.
- When touching an area:
  - fix bad patterns instead of copying them into new code;
  - trim comments that narrate history instead of adding to them;
  - remove dead code. If unsure, ask;
  - look for opportunities to simplify and to improve stability and readability.

## Tests

- New or changed `lib/core` logic ships with native tests in the same change.
- Test the unhappy paths too: contact bounce, garbage and wrong-but-valid rotary codes, the 12↔1 "position 6" state, corrupt and truncated frames, resync after garbage, B disappearing or rebooting mid-stream, counter wrap-around, the first reading after boot.
- `lib/hal` and `src/` are verified on the bench, not with tests, unless something is very specific or critical.

## Console and LED

- English only.
- Use the same terms everywhere (module, channel, rotary, encoder, selector, master mode, binding, unit A/B) in code, the console, the docs and the plan.
- Console views show label/value columns, not sentences. Error lines are short and say what happened.
- Each LED colour or pattern has exactly one meaning, as listed in the plan.
