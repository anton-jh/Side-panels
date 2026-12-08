#include <unity.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "link_messages.h"
#include "state_sender.h"

using namespace std::chrono_literals;

namespace {

InputState stateWith(uint8_t button) {
    InputState s;
    s.ready = true;
    s.numModules = 2;
    s.board[0] = button;
    return s;
}

// Decodes a sent frame back to its seq and state, through the real receiver.
struct Sent {
    uint8_t seq;
    InputState state;
};

std::optional<Sent> decode(std::span<const uint8_t> bytes) {
    FrameReceiver receiver;
    std::optional<Sent> sent;
    for (const uint8_t byte : bytes) {
        if (const auto frame = receiver.feed(byte)) {
            TEST_ASSERT_TRUE(frame->type == FrameType::State);
            const auto state = parseState(frame->payload);
            TEST_ASSERT_TRUE(state.has_value());
            sent = Sent{frame->seq, *state};
        }
    }
    return sent;
}

void test_first_poll_always_sends() {
    StateSender sender;
    const auto bytes = sender.poll(stateWith(0x01), 0us);
    TEST_ASSERT_TRUE(bytes.has_value());
    const auto sent = decode(*bytes);
    TEST_ASSERT_TRUE(sent.has_value());
    TEST_ASSERT_EQUAL_UINT8(0, sent->seq);
    TEST_ASSERT_TRUE(sent->state == stateWith(0x01));
}

void test_unchanged_state_is_resent_every_10_ms() {
    StateSender sender;
    std::vector<Micros> sentAt;
    for (Micros t = 0us; t <= 50ms; t += 100us) {
        if (sender.poll(stateWith(0x01), t)) sentAt.push_back(t);
    }
    TEST_ASSERT_EQUAL_size_t(6, sentAt.size());
    for (std::size_t i = 0; i < sentAt.size(); ++i) {
        TEST_ASSERT_EQUAL_INT64(Micros{10ms * static_cast<int>(i)}.count(), sentAt[i].count());
    }
}

void test_constant_changes_are_limited_to_every_2_ms() {
    StateSender sender;
    int sends = 0;
    Micros last{-1};
    for (int i = 0; i < 1000; ++i) {  // a change every 100 us for 100 ms
        const Micros t = 100us * i;
        if (sender.poll(stateWith(static_cast<uint8_t>(i)), t)) {
            if (last >= 0us) TEST_ASSERT_TRUE(t - last >= 2ms);
            last = t;
            ++sends;
        }
    }
    TEST_ASSERT_EQUAL(50, sends);
}

void test_change_right_after_a_send_waits_for_the_minimum_interval() {
    StateSender sender;
    TEST_ASSERT_TRUE(sender.poll(stateWith(0x00), 0us).has_value());
    TEST_ASSERT_FALSE(sender.poll(stateWith(0x01), 500us).has_value());
    TEST_ASSERT_FALSE(sender.poll(stateWith(0x01), 1999us).has_value());
    const auto bytes = sender.poll(stateWith(0x01), 2ms);
    TEST_ASSERT_TRUE(bytes.has_value());
    TEST_ASSERT_TRUE(decode(*bytes)->state == stateWith(0x01));
}

void test_change_that_reverts_before_it_was_sent_is_not_sent() {
    StateSender sender;
    TEST_ASSERT_TRUE(sender.poll(stateWith(0x00), 0us).has_value());
    TEST_ASSERT_FALSE(sender.poll(stateWith(0x01), 1ms).has_value());
    TEST_ASSERT_FALSE(sender.poll(stateWith(0x00), 2ms).has_value());  // same as last sent
    TEST_ASSERT_TRUE(sender.poll(stateWith(0x00), 10ms).has_value());
}

void test_seq_counts_up_and_wraps() {
    StateSender sender;
    for (int i = 0; i < 300; ++i) {
        const auto bytes = sender.poll(stateWith(static_cast<uint8_t>(i)), 10ms * i);
        TEST_ASSERT_TRUE(bytes.has_value());
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(i), decode(*bytes)->seq);
    }
}

void test_state_without_modules_is_never_sent_and_is_counted() {
    StateSender sender;
    TEST_ASSERT_FALSE(sender.poll(InputState{}, 0us).has_value());  // scanner hasn't published
    TEST_ASSERT_FALSE(sender.poll(InputState{}, 20ms).has_value());
    TEST_ASSERT_EQUAL_UINT32(2, sender.unencodableStates());
    TEST_ASSERT_TRUE(sender.poll(stateWith(0), 21ms).has_value());
}

void test_custom_timing() {
    StateSender sender({.minInterval = 5ms, .maxInterval = 20ms});
    TEST_ASSERT_TRUE(sender.poll(stateWith(0), 0us).has_value());
    TEST_ASSERT_FALSE(sender.poll(stateWith(1), 4ms).has_value());
    TEST_ASSERT_TRUE(sender.poll(stateWith(1), 5ms).has_value());
    TEST_ASSERT_FALSE(sender.poll(stateWith(1), 24ms).has_value());
    TEST_ASSERT_TRUE(sender.poll(stateWith(1), 25ms).has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_poll_always_sends);
    RUN_TEST(test_unchanged_state_is_resent_every_10_ms);
    RUN_TEST(test_constant_changes_are_limited_to_every_2_ms);
    RUN_TEST(test_change_right_after_a_send_waits_for_the_minimum_interval);
    RUN_TEST(test_change_that_reverts_before_it_was_sent_is_not_sent);
    RUN_TEST(test_seq_counts_up_and_wraps);
    RUN_TEST(test_state_without_modules_is_never_sent_and_is_counted);
    RUN_TEST(test_custom_timing);
    return UNITY_END();
}
