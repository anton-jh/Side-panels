#include <unity.h>

#include <cstdint>
#include <span>
#include <vector>

#include "hid_report_sender.h"

namespace {

struct Sent {
    uint8_t id;
    std::vector<uint8_t> payload;
};

// Stands in for the endpoint: records what was offered and accepts it unless told otherwise.
struct FakeEndpoint {
    std::vector<Sent> offered;
    bool accept = true;

    bool operator()(ReportId id, std::span<const uint8_t> payload) {
        offered.push_back({id.value, {payload.begin(), payload.end()}});
        return accept;
    }
};

std::vector<uint8_t> idsOf(const std::vector<Sent>& sent) {
    std::vector<uint8_t> ids;
    for (const Sent& s : sent) ids.push_back(s.id);
    return ids;
}

void assertIds(const std::vector<uint8_t>& expected, const std::vector<Sent>& sent) {
    const std::vector<uint8_t> actual = idsOf(sent);
    TEST_ASSERT_EQUAL_size_t(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) TEST_ASSERT_EQUAL_UINT8(expected[i], actual[i]);
}

using std::chrono::microseconds;
using std::chrono::milliseconds;

constexpr Micros kStart = milliseconds{1000};
constexpr Micros kRefresh = HidSendTiming{}.refreshInterval;

void pollTimes(HidReportSender& sender, const Outputs& outputs, FakeEndpoint& endpoint, int times,
               Micros now = kStart) {
    for (int i = 0; i < times; ++i) sender.poll(outputs, now, endpoint);
}

// The first polls after boot send every report once, one per call, then nothing.
void settle(HidReportSender& sender, const Outputs& outputs, FakeEndpoint& endpoint) {
    pollTimes(sender, outputs, endpoint, static_cast<int>(kNumReports));
    endpoint.offered.clear();
}

void test_first_polls_send_every_report_once() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    const Outputs outputs;
    pollTimes(sender, outputs, endpoint, 10);
    assertIds({1, 2, 5}, endpoint.offered);
    TEST_ASSERT_EQUAL_UINT32(3, sender.sentCount());
}

void test_only_changed_reports_are_sent() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    outputs.joystick(Joystick::B).setButton(JoyButton{3}, true);
    pollTimes(sender, outputs, endpoint, 5);
    assertIds({2}, endpoint.offered);
    TEST_ASSERT_EQUAL_HEX8(0x04, endpoint.offered[0].payload[0]);
}

void test_a_change_undone_before_sending_sends_nothing() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    outputs.joystick(Joystick::A).setButton(JoyButton{1}, true);
    outputs.joystick(Joystick::A).setButton(JoyButton{1}, false);
    pollTimes(sender, outputs, endpoint, 3);
    TEST_ASSERT_EQUAL_size_t(0, endpoint.offered.size());
}

void test_changed_reports_take_turns() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    // JA changes on every call; JB and the keyboard still get their turn.
    outputs.joystick(Joystick::B).setButton(JoyButton{1}, true);
    outputs.keyboard().set(Key{0x04}, true);
    for (uint16_t value = 0; value < 4; ++value) {
        outputs.joystick(Joystick::A).setAxis(JoyAxis::X, value);
        sender.poll(outputs, kStart, endpoint);
    }
    assertIds({1, 2, 5, 1}, endpoint.offered);
}

void test_refused_report_is_offered_again() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    outputs.keyboard().set(Key{0x04}, true);
    endpoint.accept = false;
    sender.poll(outputs, kStart, endpoint);
    TEST_ASSERT_EQUAL_UINT32(1, sender.refusedCount());
    TEST_ASSERT_EQUAL_UINT32(3, sender.sentCount());

    endpoint.accept = true;
    pollTimes(sender, outputs, endpoint, 3);
    assertIds({5, 5}, endpoint.offered);
    TEST_ASSERT_EQUAL_UINT32(4, sender.sentCount());
}

void test_resend_all_sends_every_report_once_more() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    outputs.joystick(Joystick::A).setButton(JoyButton{128}, true);
    settle(sender, outputs, endpoint);

    sender.resendAll();
    pollTimes(sender, outputs, endpoint, 10);
    assertIds({1, 2, 5}, endpoint.offered);
    TEST_ASSERT_EQUAL_HEX8(0x80, endpoint.offered[0].payload[15]);
}

void test_change_during_resend_sends_the_latest_state() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    sender.resendAll();
    sender.poll(outputs, kStart, endpoint);
    outputs.joystick(Joystick::B).setHat(HatDirection::Left);
    pollTimes(sender, outputs, endpoint, 10);
    TEST_ASSERT_EQUAL_size_t(3, endpoint.offered.size());
    for (const Sent& s : endpoint.offered) {
        if (s.id == 2) TEST_ASSERT_EQUAL_HEX8(static_cast<uint8_t>(HatDirection::Left), s.payload[32]);
    }
}

void test_unchanged_reports_are_refreshed_after_the_interval() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    outputs.joystick(Joystick::A).setButton(JoyButton{7}, true);
    settle(sender, outputs, endpoint);

    pollTimes(sender, outputs, endpoint, 5, kStart + kRefresh - microseconds{1});
    TEST_ASSERT_EQUAL_size_t(0, endpoint.offered.size());

    pollTimes(sender, outputs, endpoint, 5, kStart + kRefresh);
    assertIds({1, 2, 5}, endpoint.offered);
    TEST_ASSERT_EQUAL_HEX8(0x40, endpoint.offered[0].payload[0]);  // the held button, unchanged
}

void test_refresh_interval_counts_from_each_reports_last_send() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    outputs.joystick(Joystick::B).setButton(JoyButton{1}, true);
    pollTimes(sender, outputs, endpoint, 1, kStart + milliseconds{6});  // JB sent at +6 ms
    endpoint.offered.clear();

    pollTimes(sender, outputs, endpoint, 5, kStart + kRefresh);  // JA and the keyboard are due, JB not
    assertIds({5, 1}, endpoint.offered);  // turns start after JB, the last one sent
    endpoint.offered.clear();

    pollTimes(sender, outputs, endpoint, 5, kStart + milliseconds{6} + kRefresh);
    assertIds({2}, endpoint.offered);
}

void test_changed_report_goes_before_a_due_refresh() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    outputs.keyboard().set(Key{0x04}, true);
    pollTimes(sender, outputs, endpoint, 1, kStart + kRefresh);  // JA and JB are due too
    assertIds({5}, endpoint.offered);
}

void test_refused_refresh_is_offered_again() {
    HidReportSender sender;
    FakeEndpoint endpoint;
    Outputs outputs;
    settle(sender, outputs, endpoint);

    endpoint.accept = false;
    pollTimes(sender, outputs, endpoint, 1, kStart + kRefresh);
    endpoint.accept = true;
    pollTimes(sender, outputs, endpoint, 1, kStart + kRefresh);
    assertIds({1, 1}, endpoint.offered);
    TEST_ASSERT_EQUAL_UINT32(1, sender.refusedCount());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_polls_send_every_report_once);
    RUN_TEST(test_only_changed_reports_are_sent);
    RUN_TEST(test_a_change_undone_before_sending_sends_nothing);
    RUN_TEST(test_changed_reports_take_turns);
    RUN_TEST(test_refused_report_is_offered_again);
    RUN_TEST(test_resend_all_sends_every_report_once_more);
    RUN_TEST(test_change_during_resend_sends_the_latest_state);
    RUN_TEST(test_unchanged_reports_are_refreshed_after_the_interval);
    RUN_TEST(test_refresh_interval_counts_from_each_reports_last_send);
    RUN_TEST(test_changed_report_goes_before_a_due_refresh);
    RUN_TEST(test_refused_refresh_is_offered_again);
    return UNITY_END();
}
