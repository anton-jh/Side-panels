#include <unity.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "heartbeat_sender.h"

using namespace std::chrono_literals;

namespace {

struct Sent {
    uint8_t seq;
    Heartbeat heartbeat;
};

// Decodes a sent frame through the real receiver.
std::optional<Sent> decode(std::span<const uint8_t> bytes) {
    FrameReceiver receiver;
    std::optional<Sent> sent;
    for (const uint8_t byte : bytes) {
        if (const auto frame = receiver.feed(byte)) {
            TEST_ASSERT_TRUE(frame->type == FrameType::Heartbeat);
            const auto heartbeat = parseHeartbeat(frame->payload);
            TEST_ASSERT_TRUE(heartbeat.has_value());
            sent = Sent{frame->seq, *heartbeat};
        }
    }
    return sent;
}

void test_first_poll_sends() {
    HeartbeatSender sender;
    const auto bytes = sender.poll(Heartbeat{0x0412D334}, 5ms);
    TEST_ASSERT_TRUE(bytes.has_value());
    const auto sent = decode(*bytes);
    TEST_ASSERT_TRUE(sent.has_value());
    TEST_ASSERT_EQUAL_UINT8(0, sent->seq);
    TEST_ASSERT_EQUAL_HEX32(0x0412D334, sent->heartbeat.buildId);
}

void test_sends_every_20_ms() {
    HeartbeatSender sender;
    TEST_ASSERT_TRUE(sender.poll(Heartbeat{}, 0us).has_value());
    TEST_ASSERT_FALSE(sender.poll(Heartbeat{}, 19999us).has_value());
    TEST_ASSERT_TRUE(sender.poll(Heartbeat{}, 20ms).has_value());
    TEST_ASSERT_FALSE(sender.poll(Heartbeat{}, 20ms).has_value());

    std::vector<Micros> sentAt;
    for (Micros t = 20ms; t < 1s; t += 1ms) {
        if (sender.poll(Heartbeat{}, t)) sentAt.push_back(t);
    }
    TEST_ASSERT_EQUAL_size_t(48, sentAt.size());  // 40 ms … 980 ms
    for (std::size_t i = 1; i < sentAt.size(); ++i) {
        TEST_ASSERT_EQUAL_INT64(20000, (sentAt[i] - sentAt[i - 1]).count());
    }
}

void test_a_late_poll_restarts_the_interval() {
    HeartbeatSender sender;
    TEST_ASSERT_TRUE(sender.poll(Heartbeat{}, 0us).has_value());
    TEST_ASSERT_TRUE(sender.poll(Heartbeat{}, 35ms).has_value());
    TEST_ASSERT_FALSE(sender.poll(Heartbeat{}, 54ms).has_value());
    TEST_ASSERT_TRUE(sender.poll(Heartbeat{}, 55ms).has_value());
}

void test_seq_counts_up_and_wraps() {
    HeartbeatSender sender;
    for (int i = 0; i < 300; ++i) {
        const auto bytes = sender.poll(Heartbeat{}, 20ms * i);
        TEST_ASSERT_TRUE(bytes.has_value());
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(i), decode(*bytes)->seq);
    }
}

void test_works_after_hours_of_uptime() {
    HeartbeatSender sender;
    TEST_ASSERT_TRUE(sender.poll(Heartbeat{}, 100h).has_value());
    TEST_ASSERT_FALSE(sender.poll(Heartbeat{}, 100h + 19ms).has_value());
    TEST_ASSERT_TRUE(sender.poll(Heartbeat{}, 100h + 20ms).has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_poll_sends);
    RUN_TEST(test_sends_every_20_ms);
    RUN_TEST(test_a_late_poll_restarts_the_interval);
    RUN_TEST(test_seq_counts_up_and_wraps);
    RUN_TEST(test_works_after_hours_of_uptime);
    return UNITY_END();
}
