#include "analog_command.h"

#include <cinttypes>
#include <cstring>

#include "analog_view.h"

void AnalogCommand::begin(Console& console) {
    console_ = &console;
    console.add<&AnalogCommand::cmdAnalog>("analog", "4051 channels in mV; 'analog watch' prints noise", *this);
}

void AnalogCommand::cmdAnalog(CommandArgs args, TextOut& out) {
    const bool watch = args.size() == 2 && std::strcmp(args[1], "watch") == 0;
    if (args.size() != 1 && !watch) {
        out.print("usage: analog\n"
                  "       analog watch\n");
        return;
    }
    const ScannerSnapshot snapshot = scanner_.snapshot();
    if (snapshot.sequence == 0) {
        out.print("error: no scan yet\n");
        return;
    }

    if (!watch) {
        printAnalogReadings(snapshot.visitMv, out);
    }
    printStatus(snapshot, out);
    if (watch) {
        window_ = {};
        lastVisits_ = snapshot.visits;
        windowStart_ = snapshot.at;
        out.print("watching, a table every second, Enter stops\n");
        console_->startWatch(*this);
    }
}

// Picks up each new visit: the console polls about every millisecond, and a channel is visited
// every 6.4 ms.
void AnalogCommand::poll(TextOut& out) {
    const ScannerSnapshot snapshot = scanner_.snapshot();
    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        if (snapshot.visits[ch] != lastVisits_[ch]) {
            window_[ch].add(snapshot.visitMv[ch]);
        }
    }
    lastVisits_ = snapshot.visits;
    if (snapshot.at - windowStart_ >= kWindow) {
        printAnalogStats(window_, out);
        window_ = {};
        windowStart_ = snapshot.at;
    }
}

void AnalogCommand::printStatus(const ScannerSnapshot& snapshot, TextOut& out) const {
    out.printf("adc_cali    %s\n", scanner_.adcCalibrated() ? "yes" : "no");
    out.printf("adc_errors  %" PRIu32 "\n", snapshot.stats.adcErrors);
    out.printf("adc_setup   %" PRIu32 "\n", scanner_.adcSetupErrors());
}
