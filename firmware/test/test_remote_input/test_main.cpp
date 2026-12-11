#include <unity.h>

#include <cstdint>
#include <vector>

#include "link_messages.h"
#include "remote_input.h"

using namespace std::chrono_literals;

namespace {

constexpr uint32_t kWiring = 0x11112222;
constexpr uint32_t kBuild = 0x0412D334;

InputState stateOfB(uint32_t bootId = 0xB007, bool ready = true) {
    InputState s;
    s.bootId = bootId;
    s.wiringHash = kWiring;
    s.buildId = kBuild;
    s.ready = ready;
    s.numModules = 1;
    s.board[0] = 0x80;
    return s;
}

// Sends states to a RemoteInput as unit B would: one frame every 10 ms, seq counting up.
struct LinkFromB {
    void send(const InputState& state, Micros at) { sendWithSeq(state, at, seq++); }

    void sendWithSeq(const InputState& state, Micros at, uint8_t frameSeq) {
        StatePayload payload{};
        const std::size_t length = encodeState(state, payload);
        TEST_ASSERT_TRUE(length > 0);
        remote.onStateFrame(Frame{FrameType::State, frameSeq, std::span<const uint8_t>(payload.data(), length)}, at);
    }

    // Sends `state` every 10 ms from `from` (inclusive) to `to` (exclusive).
    void stream(const InputState& state, Micros from, Micros to) {
        for (Micros t = from; t < to; t += 10ms) send(state, t);
    }

    RemoteInput remote{{.wiringHash = kWiring, .buildId = kBuild}};
    uint8_t seq = 0;
};

void test_absent_before_the_first_frame() {
    const RemoteInput remote({.wiringHash = kWiring, .buildId = kBuild});
    TEST_ASSERT_FALSE(remote.present(0us));
    TEST_ASSERT_FALSE(remote.current(0us).has_value());
    TEST_ASSERT_EQUAL_UINT32(0, remote.session());
    TEST_ASSERT_FALSE(remote.wiringMismatch(0us));
    TEST_ASSERT_FALSE(remote.buildMismatch(0us));
}

void test_first_ready_state_starts_session_1() {
    LinkFromB link;
    link.send(stateOfB(), 0us);
    const auto current = link.remote.current(1ms);
    TEST_ASSERT_TRUE(current.has_value());
    TEST_ASSERT_TRUE(*current == stateOfB());
    TEST_ASSERT_EQUAL_UINT32(1, link.remote.session());
}

void test_steady_stream_keeps_one_session() {
    LinkFromB link;
    link.stream(stateOfB(), 0us, 1s);
    TEST_ASSERT_TRUE(link.remote.current(1s).has_value());
    TEST_ASSERT_EQUAL_UINT32(1, link.remote.session());
    TEST_ASSERT_EQUAL_UINT32(0, link.remote.stats().lostFrames);
}

void test_absent_exactly_50_ms_after_the_last_frame() {
    LinkFromB link;
    link.send(stateOfB(), 100ms);
    TEST_ASSERT_TRUE(link.remote.current(149999us).has_value());
    TEST_ASSERT_FALSE(link.remote.current(150ms).has_value());  // never stale data
}

void test_not_ready_state_is_not_used_and_starts_no_session() {
    LinkFromB link;
    link.stream(stateOfB(0xB007, false), 0us, 50ms);
    TEST_ASSERT_TRUE(link.remote.present(45ms));
    TEST_ASSERT_FALSE(link.remote.current(45ms).has_value());
    TEST_ASSERT_EQUAL_UINT32(0, link.remote.session());
    link.send(stateOfB(), 50ms);
    TEST_ASSERT_TRUE(link.remote.current(50ms).has_value());
    TEST_ASSERT_EQUAL_UINT32(1, link.remote.session());
}

void test_return_after_an_absence_starts_a_new_session() {
    LinkFromB link;
    link.stream(stateOfB(), 0us, 100ms);
    // cable pulled for 200 ms
    link.stream(stateOfB(), 300ms, 400ms);
    TEST_ASSERT_TRUE(link.remote.current(400ms).has_value());
    TEST_ASSERT_EQUAL_UINT32(2, link.remote.session());
    TEST_ASSERT_EQUAL_UINT32(0, link.remote.stats().lostFrames);  // gaps across an absence aren't counted
}

void test_reboot_without_a_gap_starts_a_new_session_once() {
    LinkFromB link;
    link.stream(stateOfB(0xB007), 0us, 100ms);
    link.seq = 0;  // the rebooted unit starts its seq over
    link.stream(stateOfB(0xCAFE, false), 100ms, 150ms);  // new bootId, still settling
    TEST_ASSERT_FALSE(link.remote.current(145ms).has_value());
    link.stream(stateOfB(0xCAFE), 150ms, 300ms);
    TEST_ASSERT_TRUE(link.remote.current(300ms).has_value());
    TEST_ASSERT_EQUAL_UINT32(2, link.remote.session());
    TEST_ASSERT_EQUAL_UINT32(0, link.remote.stats().lostFrames);  // the seq restart isn't a loss
}

void test_reboot_straight_to_ready_starts_a_new_session() {
    LinkFromB link;
    link.stream(stateOfB(0xB007), 0us, 100ms);
    link.stream(stateOfB(0xCAFE), 100ms, 200ms);
    TEST_ASSERT_EQUAL_UINT32(2, link.remote.session());
}

void test_seq_gaps_are_counted_as_lost_frames_including_the_wrap() {
    LinkFromB link;
    link.sendWithSeq(stateOfB(), 0ms, 250);
    link.sendWithSeq(stateOfB(), 10ms, 253);  // 251, 252 lost
    link.sendWithSeq(stateOfB(), 20ms, 1);    // 254, 255, 0 lost
    link.sendWithSeq(stateOfB(), 30ms, 1);    // repeated: nothing lost
    link.sendWithSeq(stateOfB(), 40ms, 2);
    TEST_ASSERT_EQUAL_UINT32(5, link.remote.stats().lostFrames);
    TEST_ASSERT_EQUAL_UINT32(1, link.remote.session());
}

void test_invalid_payload_is_counted_and_ignored() {
    LinkFromB link;
    link.send(stateOfB(), 0us);
    const std::vector<uint8_t> garbage(20, 0xAB);
    link.remote.onStateFrame(Frame{FrameType::State, 1, garbage}, 5ms);
    link.remote.onStateFrame(Frame{FrameType::Heartbeat, 2, garbage}, 6ms);
    TEST_ASSERT_EQUAL_UINT32(2, link.remote.stats().invalidStates);
    // The invalid frames don't keep unit B present.
    TEST_ASSERT_FALSE(link.remote.current(50ms).has_value());
}

void test_mismatch_warnings_still_use_the_data() {
    LinkFromB link;
    InputState other = stateOfB();
    other.wiringHash = 0x99999999;
    other.buildId = 0x80000001;
    link.send(other, 0us);
    TEST_ASSERT_TRUE(link.remote.wiringMismatch(1ms));
    TEST_ASSERT_TRUE(link.remote.buildMismatch(1ms));
    TEST_ASSERT_TRUE(link.remote.current(1ms).has_value());
    link.send(stateOfB(), 10ms);
    TEST_ASSERT_FALSE(link.remote.wiringMismatch(11ms));
    TEST_ASSERT_FALSE(link.remote.buildMismatch(11ms));
}

void test_mismatch_warnings_end_when_unit_b_is_gone() {
    LinkFromB link;
    InputState other = stateOfB();
    other.buildId = 0x80000001;
    link.send(other, 0us);
    TEST_ASSERT_TRUE(link.remote.buildMismatch(49ms));
    TEST_ASSERT_FALSE(link.remote.buildMismatch(50ms));  // unplugged: no stale warning
}

void test_works_after_hours_of_uptime() {
    LinkFromB link;
    link.stream(stateOfB(), 100h, 100h + 100ms);
    TEST_ASSERT_TRUE(link.remote.current(100h + 100ms).has_value());
    TEST_ASSERT_FALSE(link.remote.current(100h + 140ms).has_value());
    TEST_ASSERT_EQUAL_UINT32(1, link.remote.session());
}

void test_last_state_stays_visible_while_absent() {
    LinkFromB link;
    TEST_ASSERT_FALSE(link.remote.last().has_value());
    TEST_ASSERT_FALSE(link.remote.lastFrameAt().has_value());
    link.send(stateOfB(0xB007, false), 0us);
    link.send(stateOfB(), 10ms);
    TEST_ASSERT_FALSE(link.remote.current(1s).has_value());
    TEST_ASSERT_TRUE(link.remote.last().has_value());
    TEST_ASSERT_TRUE(*link.remote.last() == stateOfB());
    TEST_ASSERT_EQUAL_INT64(10000, link.remote.lastFrameAt()->count());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_absent_before_the_first_frame);
    RUN_TEST(test_first_ready_state_starts_session_1);
    RUN_TEST(test_steady_stream_keeps_one_session);
    RUN_TEST(test_absent_exactly_50_ms_after_the_last_frame);
    RUN_TEST(test_not_ready_state_is_not_used_and_starts_no_session);
    RUN_TEST(test_return_after_an_absence_starts_a_new_session);
    RUN_TEST(test_reboot_without_a_gap_starts_a_new_session_once);
    RUN_TEST(test_reboot_straight_to_ready_starts_a_new_session);
    RUN_TEST(test_seq_gaps_are_counted_as_lost_frames_including_the_wrap);
    RUN_TEST(test_invalid_payload_is_counted_and_ignored);
    RUN_TEST(test_mismatch_warnings_still_use_the_data);
    RUN_TEST(test_mismatch_warnings_end_when_unit_b_is_gone);
    RUN_TEST(test_works_after_hours_of_uptime);
    RUN_TEST(test_last_state_stays_visible_while_absent);
    return UNITY_END();
}
