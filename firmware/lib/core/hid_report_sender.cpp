#include "hid_report_sender.h"

std::optional<std::size_t> HidReportSender::nextPending(const Outputs& outputs, Micros now) {
    current_ = packReports(outputs);

    std::optional<std::size_t> refreshDue;
    for (std::size_t offset = 0; offset < kNumReports; ++offset) {
        const std::size_t index = (nextToCheck_ + offset) % kNumReports;
        const std::optional<Delivered>& delivered = delivered_[index];
        if (!delivered || delivered->report != current_[index]) {
            return index;
        }
        if (!refreshDue && now - delivered->at >= timing_.refreshInterval) {
            refreshDue = index;
        }
    }
    return refreshDue;
}

void HidReportSender::accepted(std::size_t index, Micros now) {
    delivered_[index] = Delivered{current_[index], now};
    nextToCheck_ = (index + 1) % kNumReports;
    ++sent_;
}
