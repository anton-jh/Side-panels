#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "input_state.h"
#include "quadrature.h"

// The scanner part of a unit's wiring table: which chain bits are encoders and rotary switches,
// and which analog channels are in use (FIRMWARE_PLAN.md §5.7, docs/wiring.md).

// Not constexpr: reaching one while evaluating a consteval function is a compile error.
void wiringModuleOutOfRange();
void wiringPinOutOfRange();

// A shift-register module; module 1 is the one plugged into the main board (§1.2).
class Module {
public:
    consteval explicit Module(int number) : number_(static_cast<uint8_t>(number)) {
        if (number < 1 || number > static_cast<int>(kMaxModules)) {
            wiringModuleOutOfRange();
        }
    }

    constexpr uint8_t number() const { return number_; }

private:
    uint8_t number_;
};

// One screw terminal: a module and its J1 pin 1..8.
class Terminal {
public:
    consteval Terminal(Module module, int pin) : module_(module.number()), pin_(static_cast<uint8_t>(pin)) {
        if (pin < 1 || pin > 8) {
            wiringPinOutOfRange();
        }
    }

    constexpr uint8_t module() const { return module_; }
    constexpr uint8_t pin() const { return pin_; }

    // Where it lands in the chain read: one byte per module, J1 pin 1 = D7 = bit 7 (§1.2).
    constexpr std::size_t byteIndex() const { return module_ - 1u; }
    constexpr uint8_t bitInByte() const { return static_cast<uint8_t>(8 - pin_); }
    constexpr std::size_t chainBit() const { return byteIndex() * 8 + bitInByte(); }

    constexpr bool operator==(const Terminal&) const = default;

private:
    uint8_t module_;
    uint8_t pin_;
};

// Short names for the wiring files: T(M3, 5) = module 3, J1 pin 5.
namespace terminals {

inline constexpr Module M1{1}, M2{2}, M3{3}, M4{4}, M5{5}, M6{6}, M7{7}, M8{8}, M9{9}, M10{10}, M11{11},
    M12{12};

consteval Terminal T(Module module, int pin) { return Terminal(module, pin); }

}  // namespace terminals

struct EncoderDef {
    Terminal a;
    Terminal b;
    QuadratureConfig quadrature{};
};

struct RotaryDef {
    std::array<Terminal, 6> pins;  // switch pins 1..6; pin 7 is GND, pin 1 also goes to a J2 terminal
};

enum class AnalogUse : uint8_t { Unused, Used };

struct ScannerWiring {
    uint8_t numModules = 0;
    std::span<const EncoderDef> encoders{};
    std::span<const RotaryDef> rotaries{};
    std::array<AnalogUse, kNumAnalog> analog{};  // 4051 channel order; unused channels read 0
};

// Calls visit(Terminal) for every chain bit an encoder or a rotary uses, in table order.
template <typename Visit>
constexpr void forEachClaimedTerminal(const ScannerWiring& wiring, Visit&& visit) {
    for (const EncoderDef& encoder : wiring.encoders) {
        visit(encoder.a);
        visit(encoder.b);
    }
    for (const RotaryDef& rotary : wiring.rotaries) {
        for (const Terminal& pin : rotary.pins) {
            visit(pin);
        }
    }
}

// The chain bits an encoder or a rotary uses, in InputState.board's layout (1 = claimed).
constexpr std::array<uint8_t, kMaxModules> claimedChainBits(const ScannerWiring& wiring) {
    std::array<uint8_t, kMaxModules> claimed{};
    forEachClaimedTerminal(wiring, [&claimed](Terminal terminal) {
        uint8_t& bits = claimed[terminal.byteIndex()];
        bits = static_cast<uint8_t>(bits | (1u << terminal.bitInByte()));
    });
    return claimed;
}

enum class WiringError : uint8_t {
    None,
    NoModules,
    TooManyModules,
    TooManyEncoders,
    TooManyRotaries,
    TerminalPastLastModule,
    ChainBitUsedTwice,
};

constexpr WiringError checkWiring(const ScannerWiring& wiring) {
    if (wiring.numModules == 0) {
        return WiringError::NoModules;
    }
    if (wiring.numModules > kMaxModules) {
        return WiringError::TooManyModules;
    }
    if (wiring.encoders.size() > kMaxEncoders) {
        return WiringError::TooManyEncoders;
    }
    if (wiring.rotaries.size() > kNumRotaries) {
        return WiringError::TooManyRotaries;
    }

    std::array<bool, kMaxModules * 8> used{};
    WiringError error = WiringError::None;
    forEachClaimedTerminal(wiring, [&](Terminal terminal) {
        if (error != WiringError::None) {
            return;
        }
        if (terminal.module() > wiring.numModules) {
            error = WiringError::TerminalPastLastModule;
        } else if (used[terminal.chainBit()]) {
            error = WiringError::ChainBitUsedTwice;
        } else {
            used[terminal.chainBit()] = true;
        }
    });
    return error;
}

void wiringHasNoModules();
void wiringHasTooManyModules();
void wiringHasTooManyEncoders();
void wiringHasTooManyRotaries();
void wiringHasTerminalPastLastModule();
void wiringUsesChainBitTwice();

// Every wiring file has static_assert(wiringIsValid(kScanner)). A bad table stops the build with
// "call to non-constexpr function" naming the problem.
consteval bool wiringIsValid(const ScannerWiring& wiring) {
    switch (checkWiring(wiring)) {
        case WiringError::None:
            return true;
        case WiringError::NoModules:
            wiringHasNoModules();
            break;
        case WiringError::TooManyModules:
            wiringHasTooManyModules();
            break;
        case WiringError::TooManyEncoders:
            wiringHasTooManyEncoders();
            break;
        case WiringError::TooManyRotaries:
            wiringHasTooManyRotaries();
            break;
        case WiringError::TerminalPastLastModule:
            wiringHasTerminalPastLastModule();
            break;
        case WiringError::ChainBitUsedTwice:
            wiringUsesChainBitTwice();
            break;
    }
    return false;
}

// FNV-1a over everything the scanner decodes differently. Unit A compares unit B's value with the
// one compiled from unit B's wiring file, so a forgotten re-flash of unit B shows up.
constexpr uint32_t wiringHash(const ScannerWiring& wiring) {
    uint32_t hash = 2166136261u;
    const auto add = [&hash](std::size_t value) {
        hash = (hash ^ static_cast<uint8_t>(value)) * 16777619u;
    };
    const auto addTerminal = [&add](Terminal terminal) {
        add(terminal.module());
        add(terminal.pin());
    };

    add(wiring.numModules);
    add(wiring.encoders.size());
    for (const EncoderDef& encoder : wiring.encoders) {
        addTerminal(encoder.a);
        addTerminal(encoder.b);
        add(encoder.quadrature.stepsPerDetent.value());
        add(encoder.quadrature.invert ? 1 : 0);
    }
    add(wiring.rotaries.size());
    for (const RotaryDef& rotary : wiring.rotaries) {
        for (const Terminal& pin : rotary.pins) {
            addTerminal(pin);
        }
    }
    for (const AnalogUse use : wiring.analog) {
        add(static_cast<std::size_t>(use));
    }
    return hash;
}
