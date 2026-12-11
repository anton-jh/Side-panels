#pragma once

#include <cstdint>

#include "command_table.h"
#include "console.h"
#include "input_state.h"
#include "scanner_task.h"
#include "scanner_watchdog.h"
#include "text_out.h"
#include "wiring_types.h"

// The console `inputs` command: the unit's InputState from the scanner; `inputs watch` prints one
// line per change until Enter. Also adds the scanner's lines to `stats` (docs/console.md).
class InputsCommand final : public ConsoleWatch, public ConsoleStatsSource {
public:
    InputsCommand(const ScannerTask& scanner, const ScannerWatchdog& watchdog, const ScannerWiring& wiring)
        : scanner_(scanner), watchdog_(watchdog), wiring_(wiring) {}

    void begin(Console& console);

    void poll(TextOut& out) override;
    void printStats(TextOut& out) const override;

private:
    void cmdInputs(CommandArgs args, TextOut& out);

    const ScannerTask& scanner_;
    const ScannerWatchdog& watchdog_;
    ScannerWiring wiring_;
    Console* console_ = nullptr;
    InputState last_{};
    uint32_t lastSequence_ = 0;
};
