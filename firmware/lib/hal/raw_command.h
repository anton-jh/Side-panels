#pragma once

#include <cstdint>

#include "command_table.h"
#include "console.h"
#include "raw_chain.h"
#include "scanner_task.h"
#include "text_out.h"

// The console `raw` command: the scanner's last raw chain read, one row per module plus the tail
// bytes; `raw watch` prints every pin change until Enter (docs/shift_chain.md). The scanner
// publishes about once per millisecond, so a bounce shorter than that can fall between two looks.
class RawCommand final : public ConsoleWatch {
public:
    explicit RawCommand(const ScannerTask& scanner) : scanner_(scanner), last_(0) {}

    void begin(Console& console);

    void poll(TextOut& out) override;

private:
    void cmdRaw(CommandArgs args, TextOut& out);

    const ScannerTask& scanner_;
    Console* console_ = nullptr;
    RawChain last_;
    uint32_t lastSequence_ = 0;
};
