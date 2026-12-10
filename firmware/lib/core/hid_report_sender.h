#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "hid_outputs.h"
#include "hid_reports.h"
#include "scan_time.h"

// FIRMWARE_PLAN.md §7.6, docs/usb_hid.md.
struct HidSendTiming {
    // Windows gives a program that opens a joystick only the reports sent after that, so every
    // report is also sent unchanged at this interval: a game started with a switch held on sees it
    // within this time.
    Micros refreshInterval = std::chrono::milliseconds{10};
};

// Decides which HID report goes out next. All reports share one endpoint that takes one report
// per USB frame, so each call sends at most one: first a report that differs from what the host
// last accepted, then one that is due for its refresh, taking turns within each.
class HidReportSender {
public:
    explicit HidReportSender(HidSendTiming timing = {}) : timing_(timing) {}

    // Call only while the endpoint can take a report. `send` is
    // bool(ReportId id, std::span<const uint8_t> payload) and returns whether the report was
    // accepted. A refused report stays pending and is offered again on the next call.
    template <typename Send>
    void poll(const Outputs& outputs, Micros now, Send&& send) {
        const std::optional<std::size_t> index = nextPending(outputs, now);
        if (!index) {
            return;
        }
        const PackedReport& report = current_[*index];
        if (send(report.id, report.payload())) {
            accepted(*index, now);
        } else {
            ++refused_;
        }
    }

    // Every report counts as changed until sent: after the host (re)connects or resumes, it may
    // not know the current state.
    void resendAll() { delivered_.fill(std::nullopt); }

    uint32_t sentCount() const { return sent_; }
    uint32_t refusedCount() const { return refused_; }

private:
    struct Delivered {
        PackedReport report;
        Micros at;
    };

    // Packs every report, then picks the first changed one, else the first one due for its
    // refresh, starting after the one sent last.
    std::optional<std::size_t> nextPending(const Outputs& outputs, Micros now);
    void accepted(std::size_t index, Micros now);

    HidSendTiming timing_;
    std::array<PackedReport, kNumReports> current_{};
    std::array<std::optional<Delivered>, kNumReports> delivered_{};
    std::size_t nextToCheck_ = 0;
    uint32_t sent_ = 0;
    uint32_t refused_ = 0;
};
