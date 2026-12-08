#include "rotary12.h"

#include <array>
#include <cstddef>

namespace {

// "pin1 pin2 ... pin6" -> pin 1 in bit 0 ... pin 6 in bit 5. Written as text so the table below
// reads exactly like the truth table in FIRMWARE_PLAN.md §5.3 (pin 1 on the left); a binary
// literal would mirror it.
constexpr uint8_t bits(const char* pins, uint8_t i = 0) {
    return i == 6 ? 0 : static_cast<uint8_t>(((pins[i] == '1') ? 1u : 0u) << i) | bits(pins, i + 1);
}

constexpr std::array<Rotary12Sample, Rotary12::kPositions> kTable = {{
    //  phase 1          phase 2             position
    {bits("111110"), bits("011110")},  //  1
    {bits("111101"), bits("011101")},  //  2
    {bits("111011"), bits("011011")},  //  3
    {bits("110111"), bits("010111")},  //  4
    {bits("101111"), bits("001111")},  //  5
    {bits("011111"), bits("011111")},  //  6
    {bits("111111"), bits("011110")},  //  7
    {bits("111111"), bits("011101")},  //  8
    {bits("111111"), bits("011011")},  //  9
    {bits("111111"), bits("010111")},  // 10
    {bits("111111"), bits("001111")},  // 11
    {bits("111111"), bits("011111")},  // 12
}};

constexpr bool allCodesDiffer() {
    for (std::size_t i = 0; i < kTable.size(); ++i) {
        for (std::size_t j = i + 1; j < kTable.size(); ++j) {
            if (kTable[i] == kTable[j]) {
                return false;
            }
        }
    }
    return true;
}
static_assert(allCodesDiffer());
static_assert(bits("100000") == 0x01 && bits("000001") == 0x20, "pin 1 must be bit 0");

bool isAdjacent(uint8_t a, uint8_t b) {
    const int diff = (b - a + Rotary12::kPositions) % Rotary12::kPositions;
    return diff == 1 || diff == Rotary12::kPositions - 1;
}

}  // namespace

Rotary12::Rotary12(Rotary12Timing timing) : timing_(timing) {}

std::optional<uint8_t> Rotary12::decode(Rotary12Sample sample) {
    for (uint8_t i = 0; i < kTable.size(); ++i) {
        if (kTable[i] == sample) {
            return i;
        }
    }
    return std::nullopt;
}

void Rotary12::update(Rotary12Sample sample, Micros now) {
    const std::optional<uint8_t> candidate = decode(sample);

    // Any change of code, valid or not, restarts the stable time.
    if (sample != sample_) {
        sample_ = sample;
        sampleSince_ = now;
        if (!candidate) {
            ++invalidCodes_;
        }
    }

    if (!candidate || candidate == position_) {
        return;
    }
    // The first reading after boot has nothing to be adjacent to.
    const bool shortWait = !position_ || isAdjacent(*position_, *candidate);
    if (now - sampleSince_ >= (shortWait ? timing_.stable : timing_.jumpStable)) {
        position_ = candidate;
    }
}
