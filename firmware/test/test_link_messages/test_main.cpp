#include <unity.h>

#include <cstdint>
#include <vector>

#include "link_messages.h"

namespace {

InputState sampleState(uint8_t numModules, uint8_t numEncoders) {
    InputState s;
    s.bootId = 0xDEADBEEF;
    s.wiringHash = 0x12345678;
    s.buildId = 0x8412D334;
    s.ready = true;
    s.numModules = numModules;
    for (uint8_t i = 0; i < numModules; ++i) s.board[i] = static_cast<uint8_t>(0xA5 ^ i);
    s.numEncoders = numEncoders;
    for (uint8_t i = 0; i < numEncoders; ++i) s.encoderCount[i] = static_cast<int16_t>(i * 1000 - 16000);
    s.rotaryPos = {0, 11, kRotaryUnknown, 5};
    for (uint8_t i = 0; i < kNumAnalog; ++i) s.analogMv[i] = static_cast<uint16_t>(i * 400 + 3);
    s.diagnostics = {1, 2, 3, 65535, 5};
    return s;
}

std::vector<uint8_t> encoded(const InputState& state) {
    StatePayload payload{};
    const std::size_t length = encodeState(state, payload);
    TEST_ASSERT_TRUE(length > 0);
    return {payload.begin(), payload.begin() + static_cast<std::ptrdiff_t>(length)};
}

void assertRoundTrip(const InputState& state) {
    const auto bytes = encoded(state);
    TEST_ASSERT_EQUAL_size_t(stateSize(state.numModules, state.numEncoders), bytes.size());
    const auto parsed = parseState(bytes);
    TEST_ASSERT_TRUE(parsed.has_value());
    TEST_ASSERT_TRUE(*parsed == state);
}

void test_state_round_trip_smallest_and_largest() {
    assertRoundTrip(sampleState(1, 0));
    assertRoundTrip(sampleState(1, 32));
    assertRoundTrip(sampleState(12, 0));
    assertRoundTrip(sampleState(12, 32));
    assertRoundTrip(sampleState(9, 5));
}

void test_state_round_trip_extreme_values() {
    InputState s = sampleState(3, 2);
    s.ready = false;
    s.encoderCount[0] = -32768;
    s.encoderCount[1] = 32767;
    s.analogMv = {0, 65535, 0, 65535, 0, 65535, 0, 65535};
    assertRoundTrip(s);
}

void test_encode_refuses_counts_outside_the_board_limits() {
    StatePayload payload{};
    TEST_ASSERT_EQUAL_size_t(0, encodeState(InputState{}, payload));  // scanner hasn't published
    InputState s = sampleState(1, 0);
    s.numModules = 13;
    TEST_ASSERT_EQUAL_size_t(0, encodeState(s, payload));
    s = sampleState(1, 0);
    s.numEncoders = 33;
    TEST_ASSERT_EQUAL_size_t(0, encodeState(s, payload));
}

void test_largest_state_fits_the_planned_frame_size() {
    TEST_ASSERT_EQUAL_size_t(121, kMaxStateSize);  // + type, seq, CRC = 125 bytes (FIRMWARE_PLAN.md §6)
    TEST_ASSERT_TRUE(kMaxStateSize + kFrameOverhead <= 125);
}

void test_layout_is_little_endian_and_in_order() {
    const auto bytes = encoded(sampleState(1, 1));
    TEST_ASSERT_EQUAL_HEX8(0xEF, bytes[0]);  // bootId
    TEST_ASSERT_EQUAL_HEX8(0xDE, bytes[3]);
    TEST_ASSERT_EQUAL_HEX8(0x78, bytes[4]);  // wiringHash
    TEST_ASSERT_EQUAL_HEX8(0x34, bytes[8]);  // buildId
    TEST_ASSERT_EQUAL_HEX8(0x84, bytes[11]);
    TEST_ASSERT_EQUAL_HEX8(0x01, bytes[12]);  // flags: ready
    TEST_ASSERT_EQUAL_HEX8(1, bytes[13]);     // numModules
    TEST_ASSERT_EQUAL_HEX8(1, bytes[14]);     // numEncoders
    TEST_ASSERT_EQUAL_HEX8(0xA5, bytes[15]);  // board[0]
}

void test_wrong_length_is_rejected() {
    const auto good = encoded(sampleState(4, 3));
    for (const std::ptrdiff_t delta : {-1, 1}) {
        auto bytes = good;
        if (delta < 0) bytes.pop_back();
        else bytes.push_back(0);
        TEST_ASSERT_FALSE(parseState(bytes).has_value());
    }
    TEST_ASSERT_FALSE(parseState({}).has_value());
    TEST_ASSERT_FALSE(parseState(std::vector<uint8_t>(good.begin(), good.begin() + 10)).has_value());
}

void test_counts_that_do_not_match_the_length_are_rejected() {
    auto bytes = encoded(sampleState(4, 3));
    bytes[13] = 5;  // claims one more module than the payload holds
    TEST_ASSERT_FALSE(parseState(bytes).has_value());
    bytes[13] = 4;
    bytes[14] = 2;  // claims one encoder fewer
    TEST_ASSERT_FALSE(parseState(bytes).has_value());
}

void test_counts_beyond_the_board_limits_are_rejected() {
    // Payloads sized to match the claimed counts, so only the limit check can reject them.
    InputState tooManyModules = sampleState(12, 0);
    auto bytes = encoded(tooManyModules);
    bytes[13] = 13;
    bytes.push_back(0);
    TEST_ASSERT_FALSE(parseState(bytes).has_value());

    bytes = encoded(sampleState(1, 32));
    bytes[14] = 33;
    bytes.push_back(0);
    bytes.push_back(0);
    TEST_ASSERT_FALSE(parseState(bytes).has_value());

    bytes = encoded(sampleState(1, 0));
    bytes[13] = 0;  // no modules
    bytes.erase(bytes.begin() + 15);
    TEST_ASSERT_FALSE(parseState(bytes).has_value());
}

void test_rotary_position_out_of_range_is_rejected() {
    const auto good = encoded(sampleState(2, 0));
    const std::size_t rotaryAt = 15 + 2;  // after ids, flags, counts and the 2 board bytes; no encoders
    for (const uint8_t bad : {uint8_t{12}, uint8_t{0x80}, uint8_t{0xFE}}) {  // 12, -128, -2
        auto bytes = good;
        bytes[rotaryAt] = bad;
        TEST_ASSERT_FALSE(parseState(bytes).has_value());
    }
    auto bytes = good;
    bytes[rotaryAt] = 0xFF;  // -1 = unknown is fine
    TEST_ASSERT_TRUE(parseState(bytes).has_value());
}

void test_unknown_flag_is_rejected() {
    auto bytes = encoded(sampleState(2, 0));
    bytes[12] = 0x03;
    TEST_ASSERT_FALSE(parseState(bytes).has_value());
}

void test_heartbeat_round_trip() {
    HeartbeatPayload payload{};
    encodeHeartbeat({0x0ABCDEF1}, payload);
    const auto parsed = parseHeartbeat(payload);
    TEST_ASSERT_TRUE(parsed.has_value());
    TEST_ASSERT_EQUAL_HEX32(0x0ABCDEF1, parsed->buildId);
}

void test_heartbeat_wrong_length_is_rejected() {
    const std::vector<uint8_t> shortPayload(3, 0);
    const std::vector<uint8_t> longPayload(5, 0);
    TEST_ASSERT_FALSE(parseHeartbeat(shortPayload).has_value());
    TEST_ASSERT_FALSE(parseHeartbeat(longPayload).has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_state_round_trip_smallest_and_largest);
    RUN_TEST(test_state_round_trip_extreme_values);
    RUN_TEST(test_encode_refuses_counts_outside_the_board_limits);
    RUN_TEST(test_largest_state_fits_the_planned_frame_size);
    RUN_TEST(test_layout_is_little_endian_and_in_order);
    RUN_TEST(test_wrong_length_is_rejected);
    RUN_TEST(test_counts_that_do_not_match_the_length_are_rejected);
    RUN_TEST(test_counts_beyond_the_board_limits_are_rejected);
    RUN_TEST(test_rotary_position_out_of_range_is_rejected);
    RUN_TEST(test_unknown_flag_is_rejected);
    RUN_TEST(test_heartbeat_round_trip);
    RUN_TEST(test_heartbeat_wrong_length_is_rejected);
    return UNITY_END();
}
