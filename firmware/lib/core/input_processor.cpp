#include "input_processor.h"

#include <algorithm>

namespace {

bool bitAt(const std::array<uint8_t, kMaxModules>& bytes, Terminal terminal) {
    return ((bytes[terminal.byteIndex()] >> terminal.bitInByte()) & 1u) != 0;
}

// Checked by wiringIsValid() in every wiring file; this only keeps a table that would fail it from
// indexing past the fixed-size arrays.
ScannerWiring withinLimits(const ScannerWiring& wiring) {
    ScannerWiring clamped = wiring;
    clamped.numModules = static_cast<uint8_t>(std::min<std::size_t>(wiring.numModules, kMaxModules));
    clamped.encoders = wiring.encoders.first(std::min(wiring.encoders.size(), kMaxEncoders));
    clamped.rotaries = wiring.rotaries.first(std::min(wiring.rotaries.size(), kNumRotaries));
    return clamped;
}

}  // namespace

InputProcessor::InputProcessor(const ScannerWiring& wiring, InputProcessorConfig config)
    : wiring_(withinLimits(wiring)),
      readyAfter_(config.readyAfter),
      wiringHash_(wiringHash(wiring)),
      debounce_(config.debounce) {
    for (std::size_t i = 0; i < wiring_.encoders.size(); ++i) {
        encoders_[i] = QuadratureDecoder(wiring_.encoders[i].quadrature);
    }
    rotaries_.fill(Rotary12(config.rotary));
    analog_.fill(AnalogFilter(config.analog));
}

void InputProcessor::onChainRead(std::span<const uint8_t> raw, const ScanTick& tick, Micros now) {
    if (!firstRead_) {
        firstRead_ = now;
    }

    std::array<uint8_t, kMaxModules> levels;
    levels.fill(0xFF);  // inactive, like the bits past the end of the chain (FIRMWARE_PLAN.md §1.3)
    std::copy_n(raw.begin(), std::min<std::size_t>(raw.size(), wiring_.numModules), levels.begin());

    std::array<uint8_t, kMaxModules> logical;
    std::transform(levels.begin(), levels.end(), logical.begin(),
                   [](uint8_t level) { return static_cast<uint8_t>(~level); });

    debounce_.update(logical, now);

    for (std::size_t i = 0; i < wiring_.encoders.size(); ++i) {
        const EncoderDef& encoder = wiring_.encoders[i];
        encoders_[i].update(bitAt(logical, encoder.a), bitAt(logical, encoder.b));
    }

    // A pair is the last read before a phase change and the first read after it, one tick apart:
    // two pairs per schedule frame, with little time for the contacts to move in between.
    const RotaryPhase phase = tick.phase();
    const std::array<uint8_t, kNumRotaries> pins = rotaryPins(levels);
    if (lastPhase_ && *lastPhase_ != phase) {
        for (std::size_t i = 0; i < wiring_.rotaries.size(); ++i) {
            const Rotary12Sample sample = phase == RotaryPhase::Two
                                              ? Rotary12Sample{lastRotaryPins_[i], pins[i]}
                                              : Rotary12Sample{pins[i], lastRotaryPins_[i]};
            rotaries_[i].update(sample, now);
        }
    }
    lastPhase_ = phase;
    lastRotaryPins_ = pins;
}

void InputProcessor::onAnalog(MuxChannel channel, uint16_t millivolts, Micros now) {
    if (wiring_.analog[channel.value] == AnalogUse::Used) {
        analog_[channel.value].update(millivolts, now);
    }
}

void InputProcessor::fill(InputState& state, Micros now) const {
    state.wiringHash = wiringHash_;
    state.ready = firstRead_ && now - *firstRead_ >= readyAfter_;

    state.numModules = wiring_.numModules;
    state.board = debounce_.stable();

    state.numEncoders = static_cast<uint8_t>(wiring_.encoders.size());
    uint32_t skippedStates = 0;
    for (std::size_t i = 0; i < kMaxEncoders; ++i) {
        const bool fitted = i < wiring_.encoders.size();
        state.encoderCount[i] = fitted ? encoders_[i].count() : 0;
        skippedStates += fitted ? encoders_[i].skippedStates() : 0;
    }

    uint32_t invalidCodes = 0;
    for (std::size_t i = 0; i < kNumRotaries; ++i) {
        const bool fitted = i < wiring_.rotaries.size();
        const std::optional<uint8_t> position = fitted ? rotaries_[i].position() : std::nullopt;
        state.rotaryPos[i] = position ? static_cast<int8_t>(*position) : kRotaryUnknown;
        invalidCodes += fitted ? rotaries_[i].invalidCodes() : 0;
    }

    uint32_t outOfOrder = 0;
    for (std::size_t i = 0; i < kNumAnalog; ++i) {
        state.analogMv[i] = analog_[i].value().value_or(0);
        outOfOrder += analog_[i].outOfOrderSamples();
    }

    // Wrapping totals (docs/link.md).
    state.diagnostics.invalidRotaryCodes = static_cast<uint16_t>(invalidCodes);
    state.diagnostics.encoderSkippedStates = static_cast<uint16_t>(skippedStates);
    state.diagnostics.analogOutOfOrder = static_cast<uint16_t>(outOfOrder);
}

std::array<uint8_t, kNumRotaries> InputProcessor::rotaryPins(const std::array<uint8_t, kMaxModules>& levels) const {
    std::array<uint8_t, kNumRotaries> pins{};
    for (std::size_t i = 0; i < wiring_.rotaries.size(); ++i) {
        for (std::size_t pin = 0; pin < 6; ++pin) {
            if (bitAt(levels, wiring_.rotaries[i].pins[pin])) {
                pins[i] = static_cast<uint8_t>(pins[i] | (1u << pin));
            }
        }
    }
    return pins;
}
