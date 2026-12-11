#pragma once

#include <cstdint>

#include "command_table.h"
#include "console.h"
#include "input_state.h"
#include "remote_input.h"
#include "scanner_task.h"
#include "scanner_watchdog.h"
#include "text_out.h"
#include "wiring_types.h"

// The console `inputs` command: the unit's InputState from the scanner; `inputs watch` prints one
// line per change until Enter. Also adds the scanner's lines to `stats` (docs/console.md).
// Given unit B's RemoteInput (unit A only), `inputs b` and `inputs b watch` show unit B's last
// received state the same way, labelled with unit A's copy of unit B's wiring table.
class InputsCommand final : public ConsoleWatch, public ConsoleStatsSource {
public:
    InputsCommand(const ScannerTask& scanner, const ScannerWatchdog& watchdog, const ScannerWiring& wiring,
                  const RemoteInput* unitB = nullptr, const ScannerWiring& unitBWiring = {})
        : scanner_(scanner), watchdog_(watchdog), wiring_(wiring), unitB_(unitB), unitBWiring_(unitBWiring) {}

    void begin(Console& console);

    void poll(TextOut& out) override;
    void printStats(TextOut& out) const override;

private:
    enum class Source : uint8_t { Local, UnitB };

    void cmdInputs(CommandArgs args, TextOut& out);
    void showLocal(bool watch, TextOut& out);
    void showUnitB(bool watch, TextOut& out);
    void pollLocal(TextOut& out);
    void pollUnitB(TextOut& out);

    const ScannerTask& scanner_;
    const ScannerWatchdog& watchdog_;
    ScannerWiring wiring_;
    const RemoteInput* unitB_;
    ScannerWiring unitBWiring_;
    Console* console_ = nullptr;

    // What the running watch compares against.
    Source watched_ = Source::Local;
    InputState last_{};
    uint32_t lastSequence_ = 0;
    bool lastPresent_ = false;
    std::optional<Micros> lastFrameAt_;
};
