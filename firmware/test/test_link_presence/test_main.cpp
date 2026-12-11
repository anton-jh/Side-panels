#include <unity.h>

#include "link_presence.h"

using namespace std::chrono_literals;

namespace {

void test_absent_before_the_first_frame() {
    const LinkPresence presence(50ms);
    TEST_ASSERT_FALSE(presence.present(0us));
    TEST_ASSERT_FALSE(presence.present(1h));
}

void test_absent_exactly_at_the_timeout() {
    LinkPresence presence(50ms);
    presence.frameReceived(10ms);
    TEST_ASSERT_TRUE(presence.present(10ms));
    TEST_ASSERT_TRUE(presence.present(59999us));
    TEST_ASSERT_FALSE(presence.present(60ms));
}

void test_each_frame_extends_presence() {
    LinkPresence presence(kHeartbeatTimeout);
    for (Micros t = 0us; t < 1s; t += 20ms) {
        presence.frameReceived(t);
        TEST_ASSERT_TRUE(presence.present(t + 99ms));
    }
    TEST_ASSERT_FALSE(presence.present(1s + 100ms));
}

void test_returns_after_an_absence() {
    LinkPresence presence(kStateTimeout);
    presence.frameReceived(0us);
    TEST_ASSERT_FALSE(presence.present(200ms));
    presence.frameReceived(200ms);
    TEST_ASSERT_TRUE(presence.present(200ms));
}

void test_works_after_hours_of_uptime() {
    LinkPresence presence(50ms);
    presence.frameReceived(100h);
    TEST_ASSERT_TRUE(presence.present(100h + 49ms));
    TEST_ASSERT_FALSE(presence.present(100h + 50ms));
}

void test_last_frame_time() {
    LinkPresence presence(50ms);
    TEST_ASSERT_FALSE(presence.lastFrameAt().has_value());
    presence.frameReceived(7ms);
    presence.frameReceived(9ms);
    TEST_ASSERT_EQUAL_INT64(9000, presence.lastFrameAt()->count());
    TEST_ASSERT_FALSE(presence.present(1s));
    TEST_ASSERT_EQUAL_INT64(9000, presence.lastFrameAt()->count());  // kept while absent
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_absent_before_the_first_frame);
    RUN_TEST(test_absent_exactly_at_the_timeout);
    RUN_TEST(test_each_frame_extends_presence);
    RUN_TEST(test_returns_after_an_absence);
    RUN_TEST(test_works_after_hours_of_uptime);
    RUN_TEST(test_last_frame_time);
    return UNITY_END();
}
