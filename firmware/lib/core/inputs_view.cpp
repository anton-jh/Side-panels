#include "inputs_view.h"

#include <array>
#include <cinttypes>
#include <cstdio>

namespace {

using Text = std::array<char, 40>;

// "1 5 8", or "-" when no pin is active. Bit 7 = J1 pin 1.
Text activePins(uint8_t bits) {
    Text text{};
    std::size_t length = 0;
    for (int pin = 1; pin <= 8; ++pin) {
        if ((bits >> (8 - pin)) & 1u) {
            length += static_cast<std::size_t>(
                std::snprintf(text.data() + length, text.size() - length, length == 0 ? "%d" : " %d", pin));
        }
    }
    if (length == 0) {
        text[0] = '-';
    }
    return text;
}

Text rotaryText(int8_t position) {
    Text text{};
    if (position == kRotaryUnknown) {
        text[0] = '?';
    } else {
        std::snprintf(text.data(), text.size(), "%d", position + 1);
    }
    return text;
}

// "encoder 1"; with an empty separator "M1".
Text label(const char* name, std::size_t number, const char* separator = " ") {
    Text text{};
    std::snprintf(text.data(), text.size(), "%s%s%u", name, separator, static_cast<unsigned>(number));
    return text;
}

// Chain bits that belong to an encoder or a rotary, in InputState.board's layout.
std::array<uint8_t, kMaxModules> claimedBits(const ScannerWiring& wiring) {
    std::array<uint8_t, kMaxModules> claimed{};
    const auto claim = [&claimed](Terminal terminal) {
        if (terminal.byteIndex() < kMaxModules) {
            claimed[terminal.byteIndex()] = static_cast<uint8_t>(claimed[terminal.byteIndex()] | (1u << terminal.bitInByte()));
        }
    };
    for (const EncoderDef& encoder : wiring.encoders) {
        claim(encoder.a);
        claim(encoder.b);
    }
    for (const RotaryDef& rotary : wiring.rotaries) {
        for (const Terminal& pin : rotary.pins) {
            claim(pin);
        }
    }
    return claimed;
}

struct Diagnostic {
    const char* name;
    uint16_t InputDiagnostics::*field;
};

constexpr std::array<Diagnostic, 5> kDiagnostics{{
    {"rotary_invalid", &InputDiagnostics::invalidRotaryCodes},
    {"encoder_skipped", &InputDiagnostics::encoderSkippedStates},
    {"analog_order", &InputDiagnostics::analogOutOfOrder},
    {"scan_overruns", &InputDiagnostics::scanOverruns},
    {"link_rx_errors", &InputDiagnostics::linkRxErrors},
}};

}  // namespace

void printInputs(const InputState& state, const ScannerWiring& wiring, TextOut& out) {
    out.printf("%-16s %s\n", "ready", state.ready ? "yes" : "no");
    for (std::size_t m = 0; m < state.numModules && m < kMaxModules; ++m) {
        out.printf("%-16s %s\n", label("M", m + 1, "").data(), activePins(state.board[m]).data());
    }
    for (std::size_t i = 0; i < state.numEncoders && i < kMaxEncoders; ++i) {
        out.printf("%-16s %d\n", label("encoder", i + 1).data(), state.encoderCount[i]);
    }
    for (std::size_t i = 0; i < wiring.rotaries.size() && i < kNumRotaries; ++i) {
        out.printf("%-16s %s\n", label("rotary", i + 1).data(), rotaryText(state.rotaryPos[i]).data());
    }
    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        if (wiring.analog[ch] == AnalogUse::Used) {
            out.printf("%-16s %u mV\n", label("ch", ch).data(), state.analogMv[ch]);
        }
    }
    for (const Diagnostic& d : kDiagnostics) {
        out.printf("%-16s %u\n", d.name, state.diagnostics.*d.field);
    }
}

void printInputChanges(const InputState& before, const InputState& after, const ScannerWiring& wiring,
                       uint32_t timeMs, TextOut& out) {
    if (before.ready != after.ready) {
        out.printf("%" PRIu32 " ms  ready %s\n", timeMs, after.ready ? "yes" : "no");
    }

    const std::array<uint8_t, kMaxModules> claimed = claimedBits(wiring);
    for (std::size_t m = 0; m < after.numModules && m < kMaxModules; ++m) {
        const auto changed = static_cast<uint8_t>((before.board[m] ^ after.board[m]) & ~claimed[m]);
        for (int pin = 1; pin <= 8; ++pin) {
            const int bit = 8 - pin;
            if ((changed >> bit) & 1u) {
                out.printf("%" PRIu32 " ms  M%u pin %d %s\n", timeMs, static_cast<unsigned>(m + 1), pin,
                           ((after.board[m] >> bit) & 1u) ? "on" : "off");
            }
        }
    }

    for (std::size_t i = 0; i < after.numEncoders && i < kMaxEncoders; ++i) {
        if (before.encoderCount[i] != after.encoderCount[i]) {
            out.printf("%" PRIu32 " ms  encoder %u  %d -> %d\n", timeMs, static_cast<unsigned>(i + 1),
                       before.encoderCount[i], after.encoderCount[i]);
        }
    }
    for (std::size_t i = 0; i < wiring.rotaries.size() && i < kNumRotaries; ++i) {
        if (before.rotaryPos[i] != after.rotaryPos[i]) {
            out.printf("%" PRIu32 " ms  rotary %u  %s -> %s\n", timeMs, static_cast<unsigned>(i + 1),
                       rotaryText(before.rotaryPos[i]).data(), rotaryText(after.rotaryPos[i]).data());
        }
    }
    for (std::size_t ch = 0; ch < kNumAnalog; ++ch) {
        if (wiring.analog[ch] == AnalogUse::Used && before.analogMv[ch] != after.analogMv[ch]) {
            out.printf("%" PRIu32 " ms  ch %u  %u -> %u mV\n", timeMs, static_cast<unsigned>(ch), before.analogMv[ch],
                       after.analogMv[ch]);
        }
    }
    for (const Diagnostic& d : kDiagnostics) {
        if (before.diagnostics.*d.field != after.diagnostics.*d.field) {
            out.printf("%" PRIu32 " ms  %s  %u -> %u\n", timeMs, d.name, before.diagnostics.*d.field,
                       after.diagnostics.*d.field);
        }
    }
}
