#include "scan_schedule.h"

#include <bit>
#include <cstddef>

namespace {

constexpr bool oneAddressLinePerStep() {
    const auto& order = ScanSchedule::kChannelOrder;
    for (std::size_t i = 0; i < order.size(); ++i) {
        const MuxChannel next = order[(i + 1) % order.size()];
        if (std::popcount(static_cast<unsigned>(order[i].value ^ next.value)) != 1) {
            return false;
        }
    }
    return true;
}
static_assert(oneAddressLinePerStep());

}  // namespace

ScanSchedule::ScanSchedule(ScanTiming timing) : timing_(timing) {}

std::optional<ScanTick> ScanSchedule::poll(Micros now) {
    if (!due_) {
        due_ = now + timing_.tick;
        return std::nullopt;
    }
    if (now < *due_) {
        return std::nullopt;
    }
    if (now - *due_ >= timing_.tick) {
        ++overruns_;
        due_ = now + timing_.tick;
    } else {
        *due_ += timing_.tick;  // small lateness: stay on the grid
    }

    const uint8_t nextSlot = static_cast<uint8_t>((slot_ + 1) % kChannelOrder.size());
    const bool lastInSlot = tickInSlot_ + 1 >= timing_.ticksPerSlot;
    const ScanTick tick{kChannelOrder[slot_], lastInSlot, kChannelOrder[nextSlot]};
    if (lastInSlot) {
        slot_ = nextSlot;
        tickInSlot_ = 0;
    } else {
        ++tickInSlot_;
    }
    return tick;
}
