#include "inputs_command.h"

#include <cinttypes>
#include <cstring>

#include <esp_timer.h>

#include "inputs_view.h"

void InputsCommand::begin(Console& console) {
    console_ = &console;
    console.add<&InputsCommand::cmdInputs>("inputs", "debounced inputs; 'inputs watch' prints changes", *this);
    console.addStats(*this);
}

void InputsCommand::cmdInputs(CommandArgs args, TextOut& out) {
    const bool watch = args.size() == 2 && std::strcmp(args[1], "watch") == 0;
    if (args.size() != 1 && !watch) {
        out.print("usage: inputs\n"
                  "       inputs watch\n");
        return;
    }
    const ScannerSnapshot snapshot = scanner_.snapshot();
    if (snapshot.sequence == 0) {
        out.print("error: no scan yet\n");
        return;
    }

    printInputs(snapshot.state, wiring_, out);
    if (watch) {
        last_ = snapshot.state;
        lastSequence_ = snapshot.sequence;
        out.print("watching, Enter stops\n");
        console_->startWatch(*this);
    }
}

void InputsCommand::poll(TextOut& out) {
    const ScannerSnapshot snapshot = scanner_.snapshot();
    if (snapshot.sequence == lastSequence_) {
        return;
    }
    const auto timeMs = static_cast<uint32_t>(snapshot.at.count() / 1000);
    printInputChanges(last_, snapshot.state, wiring_, timeMs, out);
    last_ = snapshot.state;
    lastSequence_ = snapshot.sequence;
}

void InputsCommand::printStats(TextOut& out) const {
    const ScannerSnapshot snapshot = scanner_.snapshot();
    const ScannerStats& stats = snapshot.stats;
    const int64_t spanUs = (snapshot.at - stats.firstTickAt).count();
    const uint32_t rateHz =
        spanUs > 0 ? static_cast<uint32_t>(int64_t{stats.ticks - 1} * 1'000'000 / spanUs) : 0;  // average since the first tick
    const int64_t ageMs = (esp_timer_get_time() - snapshot.at.count()) / 1000;
    out.printf("scan_started       %s\n", scanner_.started() ? "yes" : "no");
    out.printf("scan_ticks         %" PRIu32 "\n", stats.ticks);
    out.printf("scan_rate_hz       %" PRIu32 "\n", rateHz);
    out.printf("scan_overruns      %" PRIu32 "\n", stats.overruns);
    out.printf("scan_longest_us    %" PRIu32 "\n", stats.longestTickUs);
    out.printf("scan_recent_us     %" PRIu32 "\n", stats.recentLongestTickUs);
    out.printf("scan_age_ms        %" PRId64 "\n", snapshot.sequence == 0 ? int64_t{-1} : ageMs);
    out.printf("scan_stalled       %s\n", watchdog_.stalled() ? "yes" : "no");
    out.printf("scan_stalls        %" PRIu32 "\n", watchdog_.stallCount());
    out.printf("scan_probe_setup   %" PRIu32 "\n", scanner_.probeSetupErrors());
}
