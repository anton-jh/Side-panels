#include <unity.h>

#include <string>

#include "byte_ring.h"

namespace {

template <std::size_t N>
std::string drain(ByteRing<N>& ring) {
    std::string s;
    while (!ring.empty()) {
        const auto block = ring.front();
        s.append(block.data(), block.size());
        ring.pop(block.size());
    }
    return s;
}

void test_starts_empty() {
    ByteRing<4> ring;
    TEST_ASSERT_TRUE(ring.empty());
    TEST_ASSERT_EQUAL(0u, ring.size());
    TEST_ASSERT_EQUAL(0u, ring.front().size());
}

void test_fifo_order() {
    ByteRing<8> ring;
    TEST_ASSERT_EQUAL(3u, ring.push("abc", 3));
    TEST_ASSERT_EQUAL(2u, ring.push("de", 2));
    TEST_ASSERT_EQUAL_STRING("abcde", drain(ring).c_str());
}

void test_full_ring_refuses_new_bytes_and_keeps_old() {
    ByteRing<4> ring;
    TEST_ASSERT_EQUAL(4u, ring.push("abcdef", 6));
    TEST_ASSERT_EQUAL(0u, ring.push("g", 1));
    TEST_ASSERT_EQUAL(4u, ring.size());
    TEST_ASSERT_EQUAL_STRING("abcd", drain(ring).c_str());
}

void test_front_splits_at_wrap_point() {
    ByteRing<4> ring;
    ring.push("abc", 3);
    ring.pop(2);                 // "c" left, head at index 2
    ring.push("def", 3);         // "cdef", wraps after "cd"
    TEST_ASSERT_EQUAL(4u, ring.size());
    const auto first = ring.front();
    TEST_ASSERT_EQUAL(2u, first.size());
    TEST_ASSERT_EQUAL_STRING("cdef", drain(ring).c_str());
}

void test_partial_pop() {
    ByteRing<4> ring;
    ring.push("abcd", 4);
    ring.pop(1);
    TEST_ASSERT_EQUAL(3u, ring.size());
    TEST_ASSERT_EQUAL_STRING("bcd", drain(ring).c_str());
}

void test_clear() {
    ByteRing<4> ring;
    ring.push("abc", 3);
    ring.pop(2);
    ring.clear();
    TEST_ASSERT_TRUE(ring.empty());
    ring.push("xyzw", 4);
    TEST_ASSERT_EQUAL_STRING("xyzw", drain(ring).c_str());
}

void test_long_run_of_wraps_keeps_order() {
    ByteRing<5> ring;
    std::string in;
    std::string out;
    for (int i = 0; i < 200; ++i) {
        const char c = static_cast<char>('a' + i % 26);
        in += c;
        TEST_ASSERT_EQUAL(1u, ring.push(&c, 1));
        if (i % 3 == 2) {
            out += drain(ring);
        }
    }
    out += drain(ring);
    TEST_ASSERT_EQUAL_STRING(in.c_str(), out.c_str());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_starts_empty);
    RUN_TEST(test_fifo_order);
    RUN_TEST(test_full_ring_refuses_new_bytes_and_keeps_old);
    RUN_TEST(test_front_splits_at_wrap_point);
    RUN_TEST(test_partial_pop);
    RUN_TEST(test_clear);
    RUN_TEST(test_long_run_of_wraps_keeps_order);
    return UNITY_END();
}
