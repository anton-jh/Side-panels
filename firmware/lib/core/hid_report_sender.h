#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "hid_outputs.h"
#include "hid_reports.h"

// Decides which HID report goes out next (FIRMWARE_PLAN.md §7.6, docs/usb_hid.md). All reports
// share one endpoint that takes one report per USB frame, so each call sends at most one: a report
// that differs from what the host last accepted, taking turns when several have changed.
class HidReportSender {
public:
    // Call only while the endpoint can take a report. `send` is
    // bool(ReportId id, std::span<const uint8_t> payload) and returns whether the report was
    // accepted. A refused report stays pending and is offered again on the next call.
    template <typename Send>
    void poll(const Outputs& outputs, Send&& send) {
        const std::optional<std::size_t> index = nextPending(outputs);
        if (!index) {
            return;
        }
        const PackedReport& report = current_[*index];
        if (send(report.id, report.payload())) {
            accepted(*index);
        } else {
            ++refused_;
        }
    }

    // Every report is sent once more, changed or not: after the host (re)connects or resumes,
    // it may not know the current state.
    void resendAll() { delivered_.fill(std::nullopt); }

    uint32_t sentCount() const { return sent_; }
    uint32_t refusedCount() const { return refused_; }

private:
    // Packs every report, then picks the first one that differs from its delivered copy,
    // starting after the one sent last.
    std::optional<std::size_t> nextPending(const Outputs& outputs);
    void accepted(std::size_t index);

    std::array<PackedReport, kNumReports> current_{};
    std::array<std::optional<PackedReport>, kNumReports> delivered_{};
    std::size_t nextToCheck_ = 0;
    uint32_t sent_ = 0;
    uint32_t refused_ = 0;
};
