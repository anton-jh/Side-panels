#pragma once

#include <cstdint>

#include "command_table.h"
#include "console_line.h"
#include "text_out.h"

// Turns console input bytes into command calls: assembles lines, dispatches them, and reports
// and counts bad lines. docs/console.md.
class ConsoleShell {
public:
    void feed(char c, TextOut& out);

    template <auto Method, typename Owner>
    bool add(const char* name, const char* help, Owner& owner) {
        return commands_.add<Method>(name, help, owner);
    }

    void printHelp(TextOut& out) const { commands_.printHelp(out); }
    void printStats(TextOut& out) const;

private:
    ConsoleLine line_;
    CommandTable commands_;
    uint32_t tooLongLines_ = 0;
    uint32_t tooManyTokenLines_ = 0;
    uint32_t unknownCommands_ = 0;
};
