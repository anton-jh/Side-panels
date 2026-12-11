#include "console.h"

#include <cinttypes>

#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <esp_timer.h>

#include "build_info.h"

void Console::begin() {
    port_.begin();
    shell_.add<&Console::cmdHelp>("help", "list commands", *this);
    shell_.add<&Console::cmdVersion>("version", "unit and firmware version", *this);
    shell_.add<&Console::cmdStats>("stats", "uptime and error counters", *this);
}

void Console::poll() {
    for (int i = 0; i < kMaxBytesPerPoll; ++i) {
        const int byte = port_.read();
        if (byte < 0) {
            break;
        }
        shell_.feed(static_cast<char>(byte), port_);
    }
    shell_.pollWatch(port_);
    port_.flush();
}

bool Console::addStats(const ConsoleStatsSource& source) {
    if (statsSourceCount_ == kMaxStatsSources) {
        ++statsRejected_;
        return false;
    }
    statsSources_[statsSourceCount_++] = &source;
    return true;
}

void Console::cmdHelp(CommandArgs, TextOut& out) {
    shell_.printHelp(out);
}

void Console::cmdVersion(CommandArgs, TextOut& out) {
    out.printf("unit      %s\n", unitName_);
    out.printf("firmware  %s\n", build_info::gitVersion());
    out.printf("built     %s\n", build_info::buildTime());
    out.printf("arduino   %s\n", ESP_ARDUINO_VERSION_STR);
    out.printf("idf       %s\n", esp_get_idf_version());
}

void Console::cmdStats(CommandArgs, TextOut& out) {
    const int64_t uptimeS = esp_timer_get_time() / 1'000'000;
    out.printf("uptime_s           %" PRId64 "\n", uptimeS);
    out.printf("console_dropped    %" PRIu32 "\n", port_.droppedByteCount());
    out.printf("console_format     %" PRIu32 "\n", port_.formatErrorCount());
    shell_.printStats(out);
    out.printf("stats_rejected     %" PRIu32 "\n", statsRejected_);
    for (std::size_t i = 0; i < statsSourceCount_; ++i) {
        statsSources_[i]->printStats(out);
    }
}
