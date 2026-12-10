#include "console_shell.h"

#include <cinttypes>

void ConsoleShell::feed(char c, TextOut& out) {
    const bool lfOfCrLf = c == '\n' && lastWasCr_;
    lastWasCr_ = c == '\r';
    if (watch_ != nullptr) {
        feedWatching(c, lfOfCrLf, out);
        return;
    }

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

// The line is still assembled so that what was typed is dropped at the line end. The LF of a
// CRLF that started the watch is not an Enter.
void ConsoleShell::feedWatching(char c, bool lfOfCrLf, TextOut& out) {
    static_cast<void>(line_.feed(c));
    if ((c == '\r' || c == '\n') && !lfOfCrLf) {
        watch_ = nullptr;
        out.print("stopped\n");
    }
}

void ConsoleShell::pollWatch(TextOut& out) {
    if (watch_ != nullptr) {
        watch_->poll(out);
    }
}

void ConsoleShell::printStats(TextOut& out) const {
    out.printf("console_too_long   %" PRIu32 "\n", tooLongLines_);
    out.printf("console_too_many   %" PRIu32 "\n", tooManyTokenLines_);
    out.printf("console_unknown    %" PRIu32 "\n", unknownCommands_);
    out.printf("console_rejected   %" PRIu32 "\n", commands_.rejectedCount());
}
