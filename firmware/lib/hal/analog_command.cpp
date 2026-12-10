#include "analog_command.h"

#include <cinttypes>
#include <cstring>

#include <esp_rom_sys.h>
#include <esp_timer.h>

#include "analog_view.h"
#include "console_args.h"
#include "scan_schedule.h"

namespace {

void printUsage(TextOut& out) {
    out.print("usage: analog\n"
              "       analog watch\n"
              "       analog settle <0-1000 us>\n");
}

}  // namespace

void AnalogCommand::begin(Console& console) {
    console_ = &console;
    console.add<&AnalogCommand::cmdAnalog>("analog", "4051 channels in mV; 'analog watch' prints noise", *this);
}

void AnalogCommand::cmdAnalog(CommandArgs args, TextOut& out) {
    if (args.size() == 1) {
        printAnalogReadings(readAll(), out);
        printStatus(out);
        return;
    }
    if (args.size() == 2 && std::strcmp(args[1], "watch") == 0) {
        window_ = {};
        windowStartUs_ = esp_timer_get_time();
        printStatus(out);
        out.print("watching, a table every second, Enter stops\n");
        console_->startWatch(*this);
        return;
    }
    if (std::strcmp(args[1], "settle") == 0 && setSettle(args, out)) {
        return;
    }
    printUsage(out);
}

bool AnalogCommand::setSettle(CommandArgs args, TextOut& out) {
    if (args.size() != 3) {
        return false;
    }
    const auto value = parseNumber(args[2]);
    if (!value || *value < 0 || *value > static_cast<long>(kMaxSettleUs)) {
        return false;
    }
    settleUs_ = static_cast<uint32_t>(*value);
    out.printf("settle_us   %" PRIu32 "\n", settleUs_);
    return true;
}

void AnalogCommand::poll(TextOut& out) {
    const std::array<uint16_t, kNumAnalog> readings = readAll();
    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        window_[ch].add(readings[ch]);
    }
    const int64_t now = esp_timer_get_time();
    if (now - windowStartUs_ >= kWindowUs) {
        printAnalogStats(window_, out);
        window_ = {};
        windowStartUs_ = now;
    }
}

// Visits the channels in the scanner's order, so each switch is the one the scanner makes.
std::array<uint16_t, kNumAnalog> AnalogCommand::readAll() {
    std::array<uint16_t, kNumAnalog> readings{};
    for (const MuxChannel channel : ScanSchedule::kChannelOrder) {
        mux_.setChannel(channel);
        esp_rom_delay_us(settleUs_);
        const int64_t start = esp_timer_get_time();
        readings[channel.value] = mux_.readMillivolts();
        lastAdcUs_ = static_cast<uint32_t>(esp_timer_get_time() - start);
    }
    return readings;
}

void AnalogCommand::printStatus(TextOut& out) const {
    out.printf("settle_us   %" PRIu32 "\n", settleUs_);
    out.printf("adc_us      %" PRIu32 "\n", lastAdcUs_);
    out.printf("adc_cali    %s\n", mux_.calibrated() ? "yes" : "no");
    out.printf("adc_errors  %" PRIu32 "\n", mux_.readErrorCount());
    out.printf("adc_setup   %" PRIu32 "\n", mux_.setupErrorCount());
}
