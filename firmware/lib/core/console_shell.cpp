#include "console_shell.h"

#include <cinttypes>

void ConsoleShell::feed(char c, TextOut& out) {
    switch (line_.feed(c)) {
        case ConsoleLine::Result::Pending:
            return;
        case ConsoleLine::Result::TooLong:
            ++tooLongLines_;
            out.print("error: line too long\n");
            return;
        case ConsoleLine::Result::TooManyTokens:
            ++tooManyTokenLines_;
            out.print("error: too many arguments\n");
            return;
        case ConsoleLine::Result::Line:
            if (commands_.dispatch(line_.tokens(), out) == CommandTable::DispatchResult::Unknown) {
                ++unknownCommands_;
                out.printf("error: unknown command: %s\n", line_.tokens()[0]);
            }
            return;
    }
}

void ConsoleShell::printStats(TextOut& out) const {
    out.printf("console_too_long   %" PRIu32 "\n", tooLongLines_);
    out.printf("console_too_many   %" PRIu32 "\n", tooManyTokenLines_);
    out.printf("console_unknown    %" PRIu32 "\n", unknownCommands_);
    out.printf("console_rejected   %" PRIu32 "\n", commands_.rejectedCount());
}
