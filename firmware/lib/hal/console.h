#pragma once

#include "console_port.h"
#include "console_shell.h"

// The debug console on USB. Owns the commands every unit has (help, version, stats); units add
// their own with add(). docs/console.md.
class Console {
public:
    Console(const char* unitName, PortOpenCheck portOpen) : unitName_(unitName), port_(portOpen) {}

    void begin();

    // Handles at most kMaxBytesPerPoll received bytes, then flushes output. Never blocks.
    void poll();

    template <auto Method, typename Owner>
    bool add(const char* name, const char* help, Owner& owner) {
        return shell_.add<Method>(name, help, owner);
    }

    void startWatch(ConsoleWatch& watch) { shell_.startWatch(watch); }

private:
    static constexpr int kMaxBytesPerPoll = 64;

    void cmdHelp(CommandArgs args, TextOut& out);
    void cmdVersion(CommandArgs args, TextOut& out);
    void cmdStats(CommandArgs args, TextOut& out);

    const char* unitName_;
    ConsolePort port_;
    ConsoleShell shell_;
};
