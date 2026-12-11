#include "inputs_command.h"

#include <cinttypes>
#include <cstring>

#include <esp_timer.h>

#include "inputs_view.h"

void InputsCommand::begin(Console& console) {
    console_ = &console;
    const char* help = unitB_ != nullptr ? "debounced inputs; 'inputs watch' prints changes; 'inputs b' for unit B"
                                         : "debounced inputs; 'inputs watch' prints changes";
    console.add<&InputsCommand::cmdInputs>("inputs", help, *this);
    console.addStats(*this);
}

void InputsCommand::cmdInputs(CommandArgs args, TextOut& out) {
    const bool unitB = args.size() >= 2 && std::strcmp(args[1], "b") == 0 && unitB_ != nullptr;
    const std::size_t sourceArgs = unitB ? 2 : 1;
    const bool watch = args.size() == sourceArgs + 1 && std::strcmp(args[sourceArgs], "watch") == 0;
    if (args.size() != sourceArgs && !watch) {
        out.print("usage: inputs\n"
                  "       inputs watch\n");
        if (unitB_ != nullptr) {
            out.print("       inputs b\n"
                      "       inputs b watch\n");
        }
        return;
    }
    if (unitB) {
        showUnitB(watch, out);
    } else {
        showLocal(watch, out);
    }
}

void InputsCommand::showLocal(bool watch, TextOut& out) {
    const ScannerSnapshot snapshot = scanner_.snapshot();
    if (snapshot.sequence == 0) {
        out.print("error: no scan yet\n");
        return;
    }

    printInputs(snapshot.state, wiring_, out);
    if (watch) {
        watched_ = Source::Local;
        last_ = snapshot.state;
        lastSequence_ = snapshot.sequence;
        out.print("watching, Enter stops\n");
        console_->startWatch(*this);
    }
}

void InputsCommand::showUnitB(bool watch, TextOut& out) {
    const Micros now{esp_timer_get_time()};
    const bool present = unitB_->present(now);
    out.printf("%-16s %s\n", "b_present", present ? "yes" : "no");
    const std::optional<InputState>& last = unitB_->last();
    if (last) {
        printInputs(*last, unitBWiring_, out);
    } else {
        out.print("none\n");
    }
    if (watch) {
        watched_ = Source::UnitB;
        last_ = last.value_or(InputState{});
        lastPresent_ = present;
        lastFrameAt_ = unitB_->lastFrameAt();
        out.print("watching, Enter stops\n");
        console_->startWatch(*this);
    }
}

void InputsCommand::poll(TextOut& out) {
    if (watched_ == Source::UnitB) {
        pollUnitB(out);
    } else {
        pollLocal(out);
    }
}

void InputsCommand::pollLocal(TextOut& out) {
    const ScannerSnapshot snapshot = scanner_.snapshot();
    if (snapshot.sequence == lastSequence_) {
        return;
    }
    const auto timeMs = static_cast<uint32_t>(snapshot.at.count() / 1000);
    printInputChanges(last_, snapshot.state, wiring_, timeMs, out);
    last_ = snapshot.state;
    lastSequence_ = snapshot.sequence;
}

void InputsCommand::pollUnitB(TextOut& out) {
    const Micros now{esp_timer_get_time()};
    const bool present = unitB_->present(now);
    if (present != lastPresent_) {
        out.printf("%" PRIu32 " ms  b_present %s\n", static_cast<uint32_t>(now.count() / 1000), present ? "yes" : "no");
        lastPresent_ = present;
    }
    const std::optional<Micros> frameAt = unitB_->lastFrameAt();
    const std::optional<InputState>& last = unitB_->last();
    if (!last || frameAt == lastFrameAt_) {
        return;
    }
    printInputChanges(last_, *last, unitBWiring_, static_cast<uint32_t>(frameAt->count() / 1000), out);
    last_ = *last;
    lastFrameAt_ = frameAt;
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
