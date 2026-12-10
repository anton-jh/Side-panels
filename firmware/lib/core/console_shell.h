#pragma once

#include <cstdint>

#include "command_table.h"
#include "console_line.h"
#include "text_out.h"

// A live console view that a command starts: polled every console pass until Enter stops it.
class ConsoleWatch {
public:
    virtual void poll(TextOut& out) = 0;

protected:
    ~ConsoleWatch() = default;
};

// Turns console input bytes into command calls: assembles lines, dispatches them, and reports
// and counts bad lines. While a watch runs, Enter stops it and anything typed is discarded.
// docs/console.md.
class ConsoleShell {
public:
    void feed(char c, TextOut& out);

    template <auto Method, typename Owner>
    bool add(const char* name, const char* help, Owner& owner) {
        return commands_.add<Method>(name, help, owner);
    }

    // Starts a watch, replacing any running one. Called by a command.
    void startWatch(ConsoleWatch& watch) { watch_ = &watch; }
    void pollWatch(TextOut& out);

    void printHelp(TextOut& out) const { commands_.printHelp(out); }
    void printStats(TextOut& out) const;

private:
    void feedWatching(char c, bool lfOfCrLf, TextOut& out);

    ConsoleLine line_;
    CommandTable commands_;
    ConsoleWatch* watch_ = nullptr;
    bool lastWasCr_ = false;
    uint32_t tooLongLines_ = 0;
    uint32_t tooManyTokenLines_ = 0;
    uint32_t unknownCommands_ = 0;
};
