#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "console_port.h"
#include "console_shell.h"

// Adds lines to the `stats` command.
class ConsoleStatsSource {
public:
    virtual void printStats(TextOut& out) const = 0;

protected:
    ~ConsoleStatsSource() = default;
};

// The debug console on USB. Owns the commands every unit has (help, version, stats); units add
// their own with add(), and more `stats` lines with addStats(). docs/console.md.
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

    // Returns false (and counts it) if all kMaxStatsSources slots are taken.
    bool addStats(const ConsoleStatsSource& source);

private:
    static constexpr int kMaxBytesPerPoll = 64;
    static constexpr std::size_t kMaxStatsSources = 4;

    void cmdHelp(CommandArgs args, TextOut& out);
    void cmdVersion(CommandArgs args, TextOut& out);
    void cmdStats(CommandArgs args, TextOut& out);

    const char* unitName_;
    ConsolePort port_;
    ConsoleShell shell_;
    std::array<const ConsoleStatsSource*, kMaxStatsSources> statsSources_{};
    std::size_t statsSourceCount_ = 0;
    uint32_t statsRejected_ = 0;
};
