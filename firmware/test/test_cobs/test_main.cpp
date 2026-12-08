#include <unity.h>

#include <array>
#include <cstdint>
#include <vector>

#include "cobs.h"

namespace {

std::vector<uint8_t> encode(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out(cobsMaxEncodedSize(data.size()));
    const auto length = cobsEncode(data, out);
    TEST_ASSERT_TRUE(length.has_value());
    out.resize(*length);
    return out;
}

void assertRoundTrip(const std::vector<uint8_t>& data) {
    const std::vector<uint8_t> encoded = encode(data);
    TEST_ASSERT_TRUE(encoded.size() <= cobsMaxEncodedSize(data.size()));
    for (const uint8_t byte : encoded) {
        TEST_ASSERT_NOT_EQUAL(0, byte);
    }
    std::vector<uint8_t> decoded(data.size());
    const auto length = cobsDecode(encoded, decoded);
    TEST_ASSERT_TRUE(length.has_value());
    TEST_ASSERT_EQUAL_size_t(data.size(), *length);
    if (!data.empty()) {
        TEST_ASSERT_EQUAL_UINT8_ARRAY(data.data(), decoded.data(), data.size());
    }
}

std::vector<uint8_t> pattern(std::size_t length, bool withZeros) {
    std::vector<uint8_t> data(length);
    for (std::size_t i = 0; i < length; ++i) {
        data[i] = withZeros ? static_cast<uint8_t>(i * 7) : static_cast<uint8_t>(i % 255 + 1);
    }
    return data;
}

void test_known_encodings() {
    TEST_ASSERT_TRUE((encode({}) == std::vector<uint8_t>{0x01}));
    TEST_ASSERT_TRUE((encode({0x00}) == std::vector<uint8_t>{0x01, 0x01}));
    TEST_ASSERT_TRUE((encode({0x11, 0x22, 0x00, 0x33}) == std::vector<uint8_t>{0x03, 0x11, 0x22, 0x02, 0x33}));
    TEST_ASSERT_TRUE((encode({0x11, 0x00, 0x00}) == std::vector<uint8_t>{0x02, 0x11, 0x01, 0x01}));
}

void test_round_trip_lengths_around_the_block_size() {
    for (const std::size_t length : {0u, 1u, 2u, 253u, 254u, 255u, 300u, 508u, 509u}) {
        assertRoundTrip(pattern(length, false));
        assertRoundTrip(pattern(length, true));
    }
}

void test_round_trip_all_zeros_and_all_ones() {
    assertRoundTrip(std::vector<uint8_t>(300, 0x00));
    assertRoundTrip(std::vector<uint8_t>(300, 0xFF));
}

void test_full_block_of_254_uses_the_maximum_size() {
    const auto data = pattern(254, false);
    const auto encoded = encode(data);
    TEST_ASSERT_EQUAL_size_t(cobsMaxEncodedSize(254), encoded.size());
    TEST_ASSERT_EQUAL_HEX8(0xFF, encoded[0]);
}

void test_encode_refuses_a_too_small_buffer() {
    const auto data = pattern(10, true);
    std::array<uint8_t, 10> out{};
    TEST_ASSERT_FALSE(cobsEncode(data, out).has_value());
}

void test_decode_rejects_a_zero_byte() {
    const std::array<uint8_t, 3> withZero{0x03, 0x00, 0x11};
    std::array<uint8_t, 8> out{};
    TEST_ASSERT_FALSE(cobsDecode(withZero, out).has_value());
    const std::array<uint8_t, 2> zeroCode{0x00, 0x01};
    TEST_ASSERT_FALSE(cobsDecode(zeroCode, out).has_value());
}

void test_decode_rejects_a_block_running_past_the_end() {
    const std::array<uint8_t, 3> truncated{0x05, 0x11, 0x22};
    std::array<uint8_t, 8> out{};
    TEST_ASSERT_FALSE(cobsDecode(truncated, out).has_value());
}

void test_decode_rejects_output_that_does_not_fit() {
    const auto encoded = encode(pattern(20, true));
    std::array<uint8_t, 19> out{};
    TEST_ASSERT_FALSE(cobsDecode(encoded, out).has_value());
}

void test_decode_rejects_an_implied_zero_that_does_not_fit() {
    const std::array<uint8_t, 3> encoded{0x02, 0x11, 0x01};  // 0x11, 0x00
    std::array<uint8_t, 1> out{};
    TEST_ASSERT_FALSE(cobsDecode(encoded, out).has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_known_encodings);
    RUN_TEST(test_round_trip_lengths_around_the_block_size);
    RUN_TEST(test_round_trip_all_zeros_and_all_ones);
    RUN_TEST(test_full_block_of_254_uses_the_maximum_size);
    RUN_TEST(test_encode_refuses_a_too_small_buffer);
    RUN_TEST(test_decode_rejects_a_zero_byte);
    RUN_TEST(test_decode_rejects_a_block_running_past_the_end);
    RUN_TEST(test_decode_rejects_output_that_does_not_fit);
    RUN_TEST(test_decode_rejects_an_implied_zero_that_does_not_fit);
    return UNITY_END();
}
