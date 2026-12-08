#include "hid_report_sender.h"

std::optional<std::size_t> HidReportSender::nextPending(const Outputs& outputs) {
    current_ = packReports(outputs);
    for (std::size_t offset = 0; offset < kNumReports; ++offset) {
        const std::size_t index = (nextToCheck_ + offset) % kNumReports;
        if (delivered_[index] != current_[index]) {
            return index;
        }
    }
    return std::nullopt;
}

void HidReportSender::accepted(std::size_t index) {
    delivered_[index] = current_[index];
    nextToCheck_ = (index + 1) % kNumReports;
    ++sent_;
}
