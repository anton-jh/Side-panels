#include <unity.h>

#include <string>

#include "../support/string_out.h"
#include "link_view.h"

using namespace std::chrono_literals;

namespace {

constexpr uint32_t kWiring = 0x11112222;
constexpr uint32_t kBuild = 0x0412D334;

InputState stateOfB() {
    InputState s;
    s.bootId = 0xB007;
    s.wiringHash = kWiring;
    s.buildId = kBuild;
    s.ready = true;
    s.numModules = 1;
    s.diagnostics.invalidRotaryCodes = 4;
    s.diagnostics.linkRxErrors = 2;
    return s;
}

void sendState(RemoteInput& remote, const InputState& state, uint8_t seq, Micros at) {
    StatePayload payload{};
    const std::size_t length = encodeState(state, payload);
    remote.onStateFrame(Frame{FrameType::State, seq, std::span<const uint8_t>(payload.data(), length)}, at);
}

void sendHeartbeat(HeartbeatMonitor& monitor, uint32_t buildId, Micros at) {
    HeartbeatPayload payload{};
    encodeHeartbeat(Heartbeat{buildId}, payload);
    monitor.onFrame(Frame{FrameType::Heartbeat, 0, payload}, at);
}

void test_port_counters() {
    LinkPortStatus port;
    port.uart = {.setupErrors = 0, .rxBytes = 1000, .txFrames = 50, .txDropped = 1,
                 .frameErrors = 2, .overflows = 3, .breaks = 4};
    port.receiver.frames = 9;
    port.receiver.crcErrors = 5;
    port.framesLastSecond = 100;
    StringOut out;
    printLinkPort(1'000'000, port, out);
    TEST_ASSERT_EQUAL_STRING("baud               1000000\n"
                             "link_setup         0\n"
                             "rx_bytes           1000\n"
                             "rx_frames          9\n"
                             "rx_frames_s        100\n"
                             "rx_cobs            0\n"
                             "rx_crc             5\n"
                             "rx_short           0\n"
                             "rx_long            0\n"
                             "rx_type            0\n"
                             "uart_frame         2\n"
                             "uart_overflow      3\n"
                             "uart_break         4\n"
                             "tx_frames          50\n"
                             "tx_dropped         1\n",
                             out.text.c_str());
}

void test_unit_b_before_any_frame() {
    const RemoteInput remote({.wiringHash = kWiring, .buildId = kBuild});
    StringOut out;
    UnitBLinkView(remote).print(5s, out);
    TEST_ASSERT_EQUAL_STRING("b_present          no\n"
                             "b_age_ms           -1\n"
                             "b_session          0\n"
                             "b_invalid          0\n"
                             "b_lost             0\n",
                             out.text.c_str());
}

void test_unit_b_present() {
    RemoteInput remote({.wiringHash = kWiring, .buildId = kBuild});
    sendState(remote, stateOfB(), 0, 100ms);
    StringOut out;
    UnitBLinkView(remote).print(103ms, out);
    TEST_ASSERT_EQUAL_STRING("b_present          yes\n"
                             "b_age_ms           3\n"
                             "b_session          1\n"
                             "b_boot_id          0000b007\n"
                             "b_wiring           11112222 ok\n"
                             "b_build            0412d334 ok\n"
                             "b_invalid          0\n"
                             "b_lost             0\n"
                             "b_rotary_invalid   4\n"
                             "b_encoder_skipped  0\n"
                             "b_analog_order     0\n"
                             "b_scan_overruns    0\n"
                             "b_link_rx_errors   2\n",
                             out.text.c_str());
}

void test_unit_b_mismatch_and_absence() {
    RemoteInput remote({.wiringHash = kWiring, .buildId = kBuild});
    InputState other = stateOfB();
    other.wiringHash = 0x99999999;
    sendState(remote, other, 0, 0us);
    StringOut present;
    UnitBLinkView(remote).print(1ms, present);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, present.text.find("b_wiring           99999999 MISMATCH\n"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, present.text.find("b_build            0412d334 ok\n"));

    StringOut absent;
    UnitBLinkView(remote).print(1s, absent);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, absent.text.find("b_present          no\n"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, absent.text.find("b_age_ms           1000\n"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, absent.text.find("b_wiring           99999999\n"));
}

void test_unit_a() {
    HeartbeatMonitor monitor(kBuild);
    StateSender sender;
    StringOut before;
    UnitALinkView(monitor, sender).print(0us, before);
    TEST_ASSERT_EQUAL_STRING("a_present          no\n"
                             "a_age_ms           -1\n"
                             "a_invalid          0\n"
                             "states_unencodable 0\n",
                             before.text.c_str());

    sendHeartbeat(monitor, 0x80000001, 10ms);
    (void)sender.poll(InputState{}, 0us);  // 0 modules: can't be encoded, counted
    StringOut after;
    UnitALinkView(monitor, sender).print(30ms, after);
    TEST_ASSERT_EQUAL_STRING("a_present          yes\n"
                             "a_age_ms           20\n"
                             "a_build            80000001 MISMATCH\n"
                             "a_invalid          0\n"
                             "states_unencodable 1\n",
                             after.text.c_str());
}

void test_summaries() {
    RemoteInput remote({.wiringHash = kWiring, .buildId = kBuild});
    InputState other = stateOfB();
    other.buildId = 1;
    sendState(remote, other, 0, 0us);
    sendState(remote, other, 3, 10ms);  // two lost
    const LinkPeerSummary b = UnitBLinkView(remote).summary(11ms);
    TEST_ASSERT_TRUE(b == (LinkPeerSummary{.present = true, .mismatch = true, .session = 1, .invalid = 0, .lost = 2}));
    TEST_ASSERT_FALSE(UnitBLinkView(remote).summary(1s).mismatch);

    HeartbeatMonitor monitor(kBuild);
    const StateSender sender;
    sendHeartbeat(monitor, kBuild, 0us);
    monitor.onFrame(Frame{FrameType::State, 0, {}}, 1ms);
    TEST_ASSERT_TRUE(UnitALinkView(monitor, sender).summary(2ms) == (LinkPeerSummary{.present = true, .mismatch = false,
                                                                       .session = 0, .invalid = 1, .lost = 0}));
}

void test_no_changes_print_nothing() {
    LinkStatus status;
    status.port.uart.rxBytes = 5;
    StringOut out;
    printLinkChanges(status, status, "b_", 0, out);
    TEST_ASSERT_EQUAL_STRING("", out.text.c_str());
}

void test_changes_skip_totals_and_rates() {
    LinkStatus before;
    LinkStatus after;
    after.port.uart.rxBytes = 500;
    after.port.uart.txFrames = 5;
    after.port.receiver.frames = 4;
    after.port.framesLastSecond = 100;
    StringOut out;
    printLinkChanges(before, after, "b_", 0, out);
    TEST_ASSERT_EQUAL_STRING("", out.text.c_str());
}

void test_error_and_peer_changes() {
    LinkStatus before;
    before.port.receiver.crcErrors = 3;
    LinkStatus after = before;
    after.port.receiver.crcErrors = 5;
    after.port.uart.frameErrors = 1;
    after.port.uart.txDropped = 2;
    after.peer = {.present = true, .mismatch = true, .session = 1, .invalid = 1, .lost = 7};
    StringOut out;
    printLinkChanges(before, after, "b_", 1234, out);
    TEST_ASSERT_EQUAL_STRING("1234 ms  rx_crc  3 -> 5\n"
                             "1234 ms  uart_frame  0 -> 1\n"
                             "1234 ms  tx_dropped  0 -> 2\n"
                             "1234 ms  b_present yes\n"
                             "1234 ms  b_mismatch yes\n"
                             "1234 ms  b_session  0 -> 1\n"
                             "1234 ms  b_invalid  0 -> 1\n"
                             "1234 ms  b_lost  0 -> 7\n",
                             out.text.c_str());

    StringOut gone;
    printLinkChanges(after, before, "a_", 2000, gone);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, gone.text.find("2000 ms  a_present no\n"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, gone.text.find("2000 ms  a_mismatch no\n"));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_port_counters);
    RUN_TEST(test_unit_b_before_any_frame);
    RUN_TEST(test_unit_b_present);
    RUN_TEST(test_unit_b_mismatch_and_absence);
    RUN_TEST(test_unit_a);
    RUN_TEST(test_summaries);
    RUN_TEST(test_no_changes_print_nothing);
    RUN_TEST(test_changes_skip_totals_and_rates);
    RUN_TEST(test_error_and_peer_changes);
    return UNITY_END();
}
