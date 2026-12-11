#include <unity.h>

#include <array>
#include <cstdint>

#include "heartbeat_monitor.h"

using namespace std::chrono_literals;

namespace {

constexpr uint32_t kBuild = 0x0412D334;

void sendHeartbeat(HeartbeatMonitor& monitor, uint32_t buildId, Micros at) {
    HeartbeatPayload payload{};
    encodeHeartbeat(Heartbeat{buildId}, payload);
    monitor.onFrame(Frame{FrameType::Heartbeat, 0, payload}, at);
}

void test_absent_before_the_first_heartbeat() {
    const HeartbeatMonitor monitor(kBuild);
    TEST_ASSERT_FALSE(monitor.present(0us));
    TEST_ASSERT_FALSE(monitor.buildMismatch(0us));
    TEST_ASSERT_FALSE(monitor.last().has_value());
    TEST_ASSERT_FALSE(monitor.lastFrameAt().has_value());
    TEST_ASSERT_EQUAL_UINT32(0, monitor.invalidHeartbeats());
}

void test_present_until_100_ms_without_a_heartbeat() {
    HeartbeatMonitor monitor(kBuild);
    sendHeartbeat(monitor, kBuild, 10ms);
    TEST_ASSERT_TRUE(monitor.present(10ms));
    TEST_ASSERT_TRUE(monitor.present(109999us));
    TEST_ASSERT_FALSE(monitor.present(110ms));
    sendHeartbeat(monitor, kBuild, 300ms);
    TEST_ASSERT_TRUE(monitor.present(300ms));
    TEST_ASSERT_EQUAL_INT64(300000, monitor.lastFrameAt()->count());
}

void test_state_frame_is_counted_and_ignored() {
    HeartbeatMonitor monitor(kBuild);
    StatePayload payload{};
    InputState state;
    state.numModules = 1;
    const std::size_t length = encodeState(state, payload);
    monitor.onFrame(Frame{FrameType::State, 0, std::span<const uint8_t>(payload.data(), length)}, 0us);
    TEST_ASSERT_EQUAL_UINT32(1, monitor.invalidHeartbeats());
    TEST_ASSERT_FALSE(monitor.present(0us));
}

void test_bad_payload_is_counted_and_ignored() {
    HeartbeatMonitor monitor(kBuild);
    const std::array<uint8_t, 3> shortPayload{1, 2, 3};
    const std::array<uint8_t, 5> longPayload{1, 2, 3, 4, 5};
    monitor.onFrame(Frame{FrameType::Heartbeat, 0, shortPayload}, 0us);
    monitor.onFrame(Frame{FrameType::Heartbeat, 1, longPayload}, 1ms);
    TEST_ASSERT_EQUAL_UINT32(2, monitor.invalidHeartbeats());
    TEST_ASSERT_FALSE(monitor.present(1ms));
    TEST_ASSERT_FALSE(monitor.last().has_value());
}

void test_build_mismatch_only_while_present() {
    HeartbeatMonitor monitor(kBuild);
    sendHeartbeat(monitor, 0x80000001, 0us);
    TEST_ASSERT_TRUE(monitor.buildMismatch(99ms));
    TEST_ASSERT_FALSE(monitor.buildMismatch(100ms));  // unit A gone: no stale warning
    TEST_ASSERT_EQUAL_HEX32(0x80000001, monitor.last()->buildId);
    sendHeartbeat(monitor, kBuild, 200ms);
    TEST_ASSERT_FALSE(monitor.buildMismatch(200ms));
}

void test_works_after_hours_of_uptime() {
    HeartbeatMonitor monitor(kBuild);
    for (Micros t = 100h; t < 100h + 1s; t += 20ms) sendHeartbeat(monitor, kBuild, t);
    TEST_ASSERT_TRUE(monitor.present(100h + 1s));
    TEST_ASSERT_FALSE(monitor.present(100h + 1s + 100ms));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_absent_before_the_first_heartbeat);
    RUN_TEST(test_present_until_100_ms_without_a_heartbeat);
    RUN_TEST(test_state_frame_is_counted_and_ignored);
    RUN_TEST(test_bad_payload_is_counted_and_ignored);
    RUN_TEST(test_build_mismatch_only_while_present);
    RUN_TEST(test_works_after_hours_of_uptime);
    return UNITY_END();
}
