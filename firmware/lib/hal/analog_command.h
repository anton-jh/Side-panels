#pragma once

#include <array>
#include <cstdint>

#include "analog_stats.h"
#include "command_table.h"
#include "console.h"
#include "input_state.h"
#include "scan_time.h"
#include "scanner_task.h"
#include "text_out.h"

// The console `analog` command: each 4051 channel's last visit; `analog watch` prints noise per
// channel every second until Enter. Takes the visits from the scanner (docs/analog.md).
class AnalogCommand final : public ConsoleWatch {
public:
    explicit AnalogCommand(const ScannerTask& scanner) : scanner_(scanner) {}

    void begin(Console& console);

    void poll(TextOut& out) override;

private:
    static constexpr Micros kWindow = std::chrono::seconds{1};

    void cmdAnalog(CommandArgs args, TextOut& out);
    void printStatus(const ScannerSnapshot& snapshot, TextOut& out) const;

    const ScannerTask& scanner_;
    Console* console_ = nullptr;
    std::array<AnalogStats, kNumAnalog> window_{};
    std::array<uint32_t, kNumAnalog> lastVisits_{};
    Micros windowStart_{};
};
