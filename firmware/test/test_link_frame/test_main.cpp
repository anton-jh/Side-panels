#include <unity.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "cobs.h"
#include "crc16.h"
#include "link_frame.h"

namespace {

std::vector<uint8_t> frameBytes(FrameType type, uint8_t seq, const std::vector<uint8_t>& payload) {
    FrameBuffer buffer{};
    const std::size_t length = encodeFrame(type, seq, payload, buffer);
    TEST_ASSERT_TRUE(length > 0);
    return {buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(length)};
}

std::vector<uint8_t> payloadOf(std::size_t length) {
    std::vector<uint8_t> payload(length);
    for (std::size_t i = 0; i < length; ++i) {
        payload[i] = static_cast<uint8_t>(i * 13);  // includes zeros
    }
    return payload;
}

// Feeds bytes and collects copies of every frame received.
struct Received {
    FrameType type;
    uint8_t seq;
    std::vector<uint8_t> payload;
};

std::vector<Received> feedAll(FrameReceiver& receiver, const std::vector<uint8_t>& bytes) {
    std::vector<Received> frames;
    for (const uint8_t byte : bytes) {
        if (const auto frame = receiver.feed(byte)) {
            frames.push_back({frame->type, frame->seq, {frame->payload.begin(), frame->payload.end()}});
        }
    }
    return frames;
}

void append(std::vector<uint8_t>& to, const std::vector<uint8_t>& bytes) {
    to.insert(to.end(), bytes.begin(), bytes.end());
}

void test_round_trip() {
    FrameReceiver receiver;
    const auto payload = payloadOf(40);
    const auto frames = feedAll(receiver, frameBytes(FrameType::State, 7, payload));
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_TRUE(frames[0].type == FrameType::State);
    TEST_ASSERT_EQUAL_UINT8(7, frames[0].seq);
    TEST_ASSERT_TRUE(frames[0].payload == payload);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().frames);
    TEST_ASSERT_EQUAL_UINT32(0, receiver.stats().errors());
}

void test_empty_and_largest_payload() {
    FrameReceiver receiver;
    std::vector<uint8_t> bytes = frameBytes(FrameType::Heartbeat, 1, {});
    append(bytes, frameBytes(FrameType::State, 2, payloadOf(kMaxFramePayload)));
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(2, frames.size());
    TEST_ASSERT_TRUE(frames[0].payload.empty());
    TEST_ASSERT_TRUE(frames[1].payload == payloadOf(kMaxFramePayload));
}

void test_encode_refuses_a_too_long_payload() {
    FrameBuffer buffer{};
    const auto payload = payloadOf(kMaxFramePayload + 1);
    TEST_ASSERT_EQUAL_size_t(0, encodeFrame(FrameType::State, 0, payload, buffer));
}

void test_frame_ends_with_the_only_zero() {
    const auto bytes = frameBytes(FrameType::State, 0, std::vector<uint8_t>(50, 0x00));
    TEST_ASSERT_EQUAL_HEX8(0x00, bytes.back());
    for (std::size_t i = 0; i + 1 < bytes.size(); ++i) {
        TEST_ASSERT_NOT_EQUAL(0, bytes[i]);
    }
}

void test_frames_back_to_back() {
    FrameReceiver receiver;
    std::vector<uint8_t> bytes;
    for (uint8_t seq = 0; seq < 20; ++seq) {
        append(bytes, frameBytes(FrameType::State, seq, payloadOf(seq)));
    }
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(20, frames.size());
    for (uint8_t seq = 0; seq < 20; ++seq) {
        TEST_ASSERT_EQUAL_UINT8(seq, frames[seq].seq);
        TEST_ASSERT_TRUE(frames[seq].payload == payloadOf(seq));
    }
}

// COBS-encodes raw bytes as a frame body, without checking them, and adds the delimiter.
std::vector<uint8_t> rawFrame(const std::vector<uint8_t>& raw) {
    std::vector<uint8_t> out(cobsMaxEncodedSize(raw.size()));
    out.resize(*cobsEncode(raw, out));
    out.push_back(0x00);
    return out;
}

// Like the other unit's ROM boot log: 115200 baud read at 1 Mbaud gives bytes full of zeros.
void test_baud_mismatched_garbage_with_zeros_then_resynchronises() {
    FrameReceiver receiver;
    std::vector<uint8_t> bytes;
    uint32_t noise = 99;
    for (int i = 0; i < 500; ++i) {
        noise = noise * 1664525u + 1013904223u;
        const auto byte = static_cast<uint8_t>(noise >> 24);
        bytes.push_back(byte < 0x40 ? 0x00 : byte);
    }
    bytes.push_back(0x00);
    append(bytes, frameBytes(FrameType::State, 8, payloadOf(20)));
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_EQUAL_UINT8(8, frames[0].seq);
    TEST_ASSERT_TRUE(frames[0].payload == payloadOf(20));
}

void test_bad_crc_is_counted_as_a_crc_error() {
    FrameReceiver receiver;
    const std::vector<uint8_t> raw = {static_cast<uint8_t>(FrameType::State), 1, 0x42, 0x12, 0x34};
    TEST_ASSERT_EQUAL_size_t(0, feedAll(receiver, rawFrame(raw)).size());
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().crcErrors);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().errors());
}

void test_invalid_cobs_is_counted_as_a_cobs_error() {
    FrameReceiver receiver;
    TEST_ASSERT_EQUAL_size_t(0, feedAll(receiver, {0x05, 0x11, 0x22, 0x00}).size());  // block runs past the end
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().cobsErrors);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().errors());
}

void test_boot_log_before_a_frame_is_dropped_and_resynchronised() {
    FrameReceiver receiver;
    const char* bootLog = "ESP-ROM:esp32s3-20210327\r\nrst:0x1 (POWERON),boot:0x8 (SPI_FAST_FLASH_BOOT)\r\n";
    std::vector<uint8_t> bytes(bootLog, bootLog + std::strlen(bootLog));
    bytes.push_back(0x00);  // whatever ends the garbage
    append(bytes, frameBytes(FrameType::State, 3, payloadOf(10)));
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_EQUAL_UINT8(3, frames[0].seq);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().errors());
}

void test_garbage_glued_to_a_frame_costs_that_frame_only() {
    FrameReceiver receiver;
    std::vector<uint8_t> bytes = {'b', 'o', 'o', 't'};  // no delimiter before the frame
    append(bytes, frameBytes(FrameType::State, 4, payloadOf(10)));
    append(bytes, frameBytes(FrameType::State, 5, payloadOf(10)));
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_EQUAL_UINT8(5, frames[0].seq);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().errors());
}

void test_frame_cut_off_halfway_then_a_good_one() {
    FrameReceiver receiver;
    const auto cut = frameBytes(FrameType::State, 1, payloadOf(60));
    std::vector<uint8_t> bytes(cut.begin(), cut.begin() + 30);  // cable pulled
    bytes.push_back(0x00);                                      // next delimiter seen
    append(bytes, frameBytes(FrameType::State, 2, payloadOf(60)));
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_EQUAL_UINT8(2, frames[0].seq);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().errors());
}

void test_every_single_bit_flip_is_rejected() {
    const auto good = frameBytes(FrameType::State, 9, payloadOf(30));
    for (std::size_t i = 0; i + 1 < good.size(); ++i) {  // not the delimiter
        for (int bit = 0; bit < 8; ++bit) {
            FrameReceiver receiver;
            auto bytes = good;
            bytes[i] = static_cast<uint8_t>(bytes[i] ^ (1u << bit));
            const auto frames = feedAll(receiver, bytes);
            // A flip may turn a byte into a delimiter and split the frame; nothing may get through.
            TEST_ASSERT_EQUAL_size_t(0, frames.size());
            TEST_ASSERT_TRUE(receiver.stats().errors() >= 1);
        }
    }
}

void test_too_long_without_delimiter_then_recovers() {
    FrameReceiver receiver;
    std::vector<uint8_t> bytes(1000, 0x55);
    bytes.push_back(0x00);
    append(bytes, frameBytes(FrameType::Heartbeat, 6, payloadOf(4)));
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_EQUAL_UINT8(6, frames[0].seq);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().tooLong);
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().errors());
}

void test_double_delimiter_is_ignored() {
    FrameReceiver receiver;
    std::vector<uint8_t> bytes = {0x00, 0x00};
    append(bytes, frameBytes(FrameType::State, 1, payloadOf(5)));
    bytes.push_back(0x00);
    const auto frames = feedAll(receiver, bytes);
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_EQUAL_UINT32(0, receiver.stats().errors());
}

void test_too_short_frame_is_counted() {
    FrameReceiver receiver;
    feedAll(receiver, {0x02, 0x01, 0x00});    // valid COBS, 1 byte of data
    feedAll(receiver, rawFrame({1, 2, 3}));   // 3 bytes: one short of type + seq + CRC
    TEST_ASSERT_EQUAL_UINT32(2, receiver.stats().tooShort);
    TEST_ASSERT_EQUAL_UINT32(2, receiver.stats().errors());
}

void test_four_byte_frame_with_empty_payload_is_valid() {
    FrameReceiver receiver;
    std::vector<uint8_t> raw = {static_cast<uint8_t>(FrameType::Heartbeat), 3};
    const uint16_t crc = crc16(raw);
    raw.push_back(static_cast<uint8_t>(crc & 0xFF));
    raw.push_back(static_cast<uint8_t>(crc >> 8));
    const auto frames = feedAll(receiver, rawFrame(raw));
    TEST_ASSERT_EQUAL_size_t(1, frames.size());
    TEST_ASSERT_TRUE(frames[0].payload.empty());
}

void test_unknown_type_with_valid_crc_is_counted() {
    FrameReceiver receiver;
    auto bytes = frameBytes(static_cast<FrameType>(0x7E), 1, payloadOf(5));
    TEST_ASSERT_EQUAL_size_t(0, feedAll(receiver, bytes).size());
    TEST_ASSERT_EQUAL_UINT32(1, receiver.stats().unknownType);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_round_trip);
    RUN_TEST(test_empty_and_largest_payload);
    RUN_TEST(test_encode_refuses_a_too_long_payload);
    RUN_TEST(test_frame_ends_with_the_only_zero);
    RUN_TEST(test_frames_back_to_back);
    RUN_TEST(test_baud_mismatched_garbage_with_zeros_then_resynchronises);
    RUN_TEST(test_bad_crc_is_counted_as_a_crc_error);
    RUN_TEST(test_invalid_cobs_is_counted_as_a_cobs_error);
    RUN_TEST(test_boot_log_before_a_frame_is_dropped_and_resynchronised);
    RUN_TEST(test_garbage_glued_to_a_frame_costs_that_frame_only);
    RUN_TEST(test_frame_cut_off_halfway_then_a_good_one);
    RUN_TEST(test_every_single_bit_flip_is_rejected);
    RUN_TEST(test_too_long_without_delimiter_then_recovers);
    RUN_TEST(test_double_delimiter_is_ignored);
    RUN_TEST(test_too_short_frame_is_counted);
    RUN_TEST(test_four_byte_frame_with_empty_payload_is_valid);
    RUN_TEST(test_unknown_type_with_valid_crc_is_counted);
    return UNITY_END();
}
