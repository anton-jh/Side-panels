#include "raw_chain_view.h"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>

namespace {

using Label = std::array<char, 16>;

Label rowLabel(const RawChain& chain, std::size_t index) {
    Label label{};
    if (chain.isTail(index)) {
        std::snprintf(label.data(), label.size(), "end+%u", static_cast<unsigned>(index - chain.numModules() + 1));
    } else {
        std::snprintf(label.data(), label.size(), "M%u", static_cast<unsigned>(index + 1));
    }
    return label;
}

}  // namespace

void printRawChain(const RawChain& chain, TextOut& out) {
    out.print("pin     12345678  hex\n");
    for (std::size_t i = 0; i < chain.numBytes(); ++i) {
        std::array<char, 9> levels{};
        for (int pin = 1; pin <= 8; ++pin) {
            levels[pin - 1] = chain.level(i, pin) ? '1' : '0';
        }
        out.printf("%-7s %s  %02x\n", rowLabel(chain, i).data(), levels.data(), chain.byte(i));
    }
}

void printRawChanges(const RawChain& before, const RawChain& after, uint32_t timeMs, TextOut& out) {
    const std::size_t numBytes = std::min(before.numBytes(), after.numBytes());
    for (std::size_t i = 0; i < numBytes; ++i) {
        if (before.byte(i) == after.byte(i)) {
            continue;
        }
        for (int pin = 1; pin <= 8; ++pin) {
            const bool was = before.level(i, pin);
            const bool now = after.level(i, pin);
            if (was != now) {
                out.printf("%" PRIu32 " ms  %s pin %d  %d -> %d\n", timeMs, rowLabel(after, i).data(), pin, was ? 1 : 0,
                           now ? 1 : 0);
            }
        }
    }
}
