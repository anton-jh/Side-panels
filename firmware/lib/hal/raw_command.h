#pragma once

#include <cstdint>

#include "command_table.h"
#include "console.h"
#include "raw_chain.h"
#include "shift_chain.h"
#include "text_out.h"

// The console `raw` command: raw chain levels, one row per module plus the tail bytes; `raw watch`
// prints every pin change until Enter. Reads the chain itself (docs/shift_chain.md).
class RawCommand final : public ConsoleWatch {
public:
    explicit RawCommand(ShiftChain& chain) : chain_(chain), last_(0) {}

    void begin(Console& console);

    void poll(TextOut& out) override;

private:
    void cmdRaw(CommandArgs args, TextOut& out);
    RawChain read();

    ShiftChain& chain_;
    Console* console_ = nullptr;
    RawChain last_;
    uint32_t reads_ = 0;
    uint32_t tailErrors_ = 0;
};
