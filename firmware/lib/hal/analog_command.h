#pragma once

#include <array>
#include <cstdint>

#include "analog_stats.h"
#include "command_table.h"
#include "console.h"
#include "input_state.h"
#include "mux_adc.h"
#include "text_out.h"

// The console `analog` command: one reading per 4051 channel; `analog watch` prints noise per
// channel every second until Enter; `analog settle <us>` sets the wait after a channel switch.
// Reads the mux itself (docs/analog.md).
class AnalogCommand final : public ConsoleWatch {
public:
    explicit AnalogCommand(MuxAdc& mux) : mux_(mux) {}

    void begin(Console& console);

    void poll(TextOut& out) override;

private:
    static constexpr uint32_t kDefaultSettleUs = 20;
    static constexpr uint32_t kMaxSettleUs = 1000;
    static constexpr int64_t kWindowUs = 1'000'000;

    void cmdAnalog(CommandArgs args, TextOut& out);
    bool setSettle(CommandArgs args, TextOut& out);
    std::array<uint16_t, kNumAnalog> readAll();
    void printStatus(TextOut& out) const;

    MuxAdc& mux_;
    Console* console_ = nullptr;
    uint32_t settleUs_ = kDefaultSettleUs;
    uint32_t lastAdcUs_ = 0;
    std::array<AnalogStats, kNumAnalog> window_{};
    int64_t windowStartUs_ = 0;
};
