#include <unity.h>

#include <array>
#include <cstddef>
#include <utility>

#include "wiring_types.h"

using namespace terminals;

namespace {

// Encoders on consecutive chain bits, starting at module 1 pin 1.
template <std::size_t... I>
consteval std::array<EncoderDef, sizeof...(I)> encodersOnConsecutivePins(std::index_sequence<I...>) {
    return {{EncoderDef{Terminal(Module(1 + static_cast<int>(I * 2 / 8)), 1 + static_cast<int>(I * 2 % 8)),
                        Terminal(Module(1 + static_cast<int>((I * 2 + 1) / 8)),
                                 1 + static_cast<int>((I * 2 + 1) % 8))}...}};
}

constexpr auto kMaxEncoderTable = encodersOnConsecutivePins(std::make_index_sequence<kMaxEncoders>{});
constexpr auto kTooManyEncoderTable = encodersOnConsecutivePins(std::make_index_sequence<kMaxEncoders + 1>{});

consteval RotaryDef rotaryOn(Module module) {
    return {{T(module, 1), T(module, 2), T(module, 3), T(module, 4), T(module, 5), T(module, 6)}};
}

constexpr std::array<RotaryDef, 5> kFiveRotaries = {
    {rotaryOn(M1), rotaryOn(M2), rotaryOn(M3), rotaryOn(M4), rotaryOn(M5)}};

constexpr std::array<EncoderDef, 2> kEncoders = {{
    {T(M3, 1), T(M3, 2)},
    {T(M3, 3), T(M3, 4), {StepsPerDetent{2}, true}},
}};
constexpr std::array<RotaryDef, 1> kRotaries = {rotaryOn(M5)};

constexpr ScannerWiring kExample{
    .numModules = 9,
    .encoders = kEncoders,
    .rotaries = kRotaries,
    .analog = {AnalogUse::Used, AnalogUse::Used},
};

void test_terminal_maps_to_chain_bit() {
    static_assert(T(M1, 1).byteIndex() == 0 && T(M1, 1).bitInByte() == 7);  // J1 pin 1 = D7, read first
    static_assert(T(M1, 8).byteIndex() == 0 && T(M1, 8).bitInByte() == 0);
    static_assert(T(M3, 5).byteIndex() == 2 && T(M3, 5).bitInByte() == 3);
    static_assert(T(M12, 8).chainBit() == 88);
    TEST_ASSERT_EQUAL(2, T(M3, 5).byteIndex());
    TEST_ASSERT_EQUAL(3, T(M3, 5).bitInByte());
}

void test_valid_tables_pass() {
    static_assert(checkWiring(kExample) == WiringError::None);
    static_assert(wiringIsValid(kExample));
    static_assert(checkWiring({.numModules = 1}) == WiringError::None);
    static_assert(checkWiring({.numModules = static_cast<uint8_t>(kMaxModules), .encoders = kMaxEncoderTable}) ==
                  WiringError::None);
    TEST_ASSERT_TRUE(checkWiring(kExample) == WiringError::None);
}

void test_module_count_limits() {
    TEST_ASSERT_TRUE(checkWiring({.numModules = 0}) == WiringError::NoModules);
    TEST_ASSERT_TRUE(checkWiring({.numModules = static_cast<uint8_t>(kMaxModules + 1)}) == WiringError::TooManyModules);
}

void test_too_many_encoders() {
    TEST_ASSERT_TRUE(checkWiring({.numModules = static_cast<uint8_t>(kMaxModules), .encoders = kTooManyEncoderTable}) ==
                     WiringError::TooManyEncoders);
}

void test_too_many_rotaries() {
    TEST_ASSERT_TRUE(checkWiring({.numModules = 5, .rotaries = std::span(kFiveRotaries).first(4)}) ==
                     WiringError::None);
    TEST_ASSERT_TRUE(checkWiring({.numModules = 5, .rotaries = kFiveRotaries}) == WiringError::TooManyRotaries);
}

void test_terminal_past_last_module() {
    TEST_ASSERT_TRUE(checkWiring({.numModules = 5, .rotaries = kRotaries}) == WiringError::None);
    TEST_ASSERT_TRUE(checkWiring({.numModules = 4, .rotaries = kRotaries}) == WiringError::TerminalPastLastModule);
    TEST_ASSERT_TRUE(checkWiring({.numModules = 2, .encoders = kEncoders}) == WiringError::TerminalPastLastModule);
}

constexpr std::array<EncoderDef, 1> kEncoderOnItself = {{{T(M1, 4), T(M1, 4)}}};
constexpr std::array<EncoderDef, 2> kEncodersSharingAPin = {{{T(M1, 1), T(M1, 2)}, {T(M1, 2), T(M1, 3)}}};
constexpr std::array<EncoderDef, 1> kEncoderOnRotaryPin = {{{T(M5, 6), T(M6, 1)}}};

void test_chain_bit_used_twice() {
    TEST_ASSERT_TRUE(checkWiring({.numModules = 1, .encoders = kEncoderOnItself}) == WiringError::ChainBitUsedTwice);
    TEST_ASSERT_TRUE(checkWiring({.numModules = 1, .encoders = kEncodersSharingAPin}) ==
                     WiringError::ChainBitUsedTwice);
    TEST_ASSERT_TRUE(checkWiring({.numModules = 6, .encoders = kEncoderOnRotaryPin, .rotaries = kRotaries}) ==
                     WiringError::ChainBitUsedTwice);
}

void test_claimed_chain_bits() {
    constexpr std::array<uint8_t, kMaxModules> claimed = claimedChainBits(kExample);
    static_assert(claimed[2] == 0xF0);  // encoders on M3 pins 1-4
    static_assert(claimed[4] == 0xFC);  // rotary on M5 pins 1-6
    for (std::size_t m = 0; m < kMaxModules; ++m) {
        TEST_ASSERT_EQUAL_HEX8(m == 2 ? 0xF0 : m == 4 ? 0xFC : 0x00, claimed[m]);
    }
    constexpr std::array<uint8_t, kMaxModules> none = claimedChainBits({.numModules = 1});
    for (const uint8_t bits : none) {
        TEST_ASSERT_EQUAL_HEX8(0, bits);
    }
}

constexpr std::array<EncoderDef, 2> kEncodersOtherPin = {
    {{T(M3, 1), T(M3, 2)}, {T(M3, 3), T(M3, 5), {StepsPerDetent{2}, true}}}};
constexpr std::array<EncoderDef, 2> kEncodersOtherSteps = {
    {{T(M3, 1), T(M3, 2)}, {T(M3, 3), T(M3, 4), {StepsPerDetent{4}, true}}}};
constexpr std::array<EncoderDef, 2> kEncodersNotInverted = {
    {{T(M3, 1), T(M3, 2)}, {T(M3, 3), T(M3, 4), {StepsPerDetent{2}, false}}}};
constexpr std::array<EncoderDef, 2> kEncodersSwapped = {
    {{T(M3, 3), T(M3, 4), {StepsPerDetent{2}, true}}, {T(M3, 1), T(M3, 2)}}};
constexpr std::array<RotaryDef, 1> kRotaryPinsSwapped = {
    {{{T(M5, 2), T(M5, 1), T(M5, 3), T(M5, 4), T(M5, 5), T(M5, 6)}}}};

void test_hash_is_stable_and_covers_the_scanner_part() {
    constexpr uint32_t hash = wiringHash(kExample);
    static_assert(hash == wiringHash(kExample));

    ScannerWiring other = kExample;
    TEST_ASSERT_EQUAL_HEX32(hash, wiringHash(other));

    const auto differs = [&](ScannerWiring changed) { return wiringHash(changed) != hash; };
    other = kExample;
    other.numModules = 10;
    TEST_ASSERT_TRUE(differs(other));
    other = kExample;
    other.encoders = kEncodersOtherPin;
    TEST_ASSERT_TRUE(differs(other));
    other.encoders = kEncodersOtherSteps;
    TEST_ASSERT_TRUE(differs(other));
    other.encoders = kEncodersNotInverted;
    TEST_ASSERT_TRUE(differs(other));
    other.encoders = kEncodersSwapped;
    TEST_ASSERT_TRUE(differs(other));
    other.encoders = std::span(kEncoders).first(1);
    TEST_ASSERT_TRUE(differs(other));
    other = kExample;
    other.rotaries = kRotaryPinsSwapped;
    TEST_ASSERT_TRUE(differs(other));
    other.rotaries = {};
    TEST_ASSERT_TRUE(differs(other));
    other = kExample;
    other.analog[7] = AnalogUse::Used;
    TEST_ASSERT_TRUE(differs(other));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_terminal_maps_to_chain_bit);
    RUN_TEST(test_valid_tables_pass);
    RUN_TEST(test_module_count_limits);
    RUN_TEST(test_too_many_encoders);
    RUN_TEST(test_too_many_rotaries);
    RUN_TEST(test_terminal_past_last_module);
    RUN_TEST(test_chain_bit_used_twice);
    RUN_TEST(test_claimed_chain_bits);
    RUN_TEST(test_hash_is_stable_and_covers_the_scanner_part);
    return UNITY_END();
}
