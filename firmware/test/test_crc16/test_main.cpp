#include <unity.h>

#include <array>
#include <cstdint>
#include <cstring>

#include "crc16.h"

namespace {

std::span<const uint8_t> bytesOf(const char* text) {
    return {reinterpret_cast<const uint8_t*>(text), std::strlen(text)};
}

void test_standard_check_value() {
    TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16(bytesOf("123456789")));
}

void test_empty_input_gives_the_initial_value() {
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, crc16({}));
}

void test_known_single_bytes() {
    const std::array<uint8_t, 1> zero{0x00};
    const std::array<uint8_t, 1> letter{'A'};
    TEST_ASSERT_EQUAL_HEX16(0xE1F0, crc16(zero));
    TEST_ASSERT_EQUAL_HEX16(0xB915, crc16(letter));
}

void test_every_single_bit_flip_changes_the_crc() {
    std::array<uint8_t, 64> data{};
    for (std::size_t i = 0; i < data.size(); ++i) {
        data[i] = static_cast<uint8_t>(i * 37 + 11);
    }
    const uint16_t good = crc16(data);
    for (std::size_t i = 0; i < data.size(); ++i) {
        for (int bit = 0; bit < 8; ++bit) {
            data[i] = static_cast<uint8_t>(data[i] ^ (1u << bit));
            TEST_ASSERT_NOT_EQUAL(good, crc16(data));
            data[i] = static_cast<uint8_t>(data[i] ^ (1u << bit));
        }
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_standard_check_value);
    RUN_TEST(test_empty_input_gives_the_initial_value);
    RUN_TEST(test_known_single_bytes);
    RUN_TEST(test_every_single_bit_flip_changes_the_crc);
    return UNITY_END();
}
