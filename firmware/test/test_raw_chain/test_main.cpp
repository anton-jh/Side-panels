#include <unity.h>

#include <initializer_list>
#include <string>

#include "../support/string_out.h"
#include "raw_chain.h"
#include "raw_chain_view.h"

namespace {

RawChain chainOf(std::size_t numModules, std::initializer_list<uint8_t> bytes) {
    RawChain chain{numModules};
    std::size_t i = 0;
    for (const uint8_t value : bytes) {
        chain.setByte(i++, value);
    }
    return chain;
}

void test_sizes_follow_module_count() {
    const RawChain chain{3};
    TEST_ASSERT_EQUAL(3, chain.numModules());
    TEST_ASSERT_EQUAL(3 + kChainTailBytes, chain.numBytes());
    TEST_ASSERT_FALSE(chain.isTail(2));
    TEST_ASSERT_TRUE(chain.isTail(3));
}

void test_module_count_is_capped_at_board_limit() {
    const RawChain chain{kMaxModules + 5};
    TEST_ASSERT_EQUAL(kMaxModules, chain.numModules());
    TEST_ASSERT_EQUAL(kMaxChainBytes, chain.numBytes());
}

void test_pin_1_is_bit_7() {
    const RawChain chain = chainOf(1, {0b1000'0001});
    TEST_ASSERT_TRUE(chain.level(0, 1));
    TEST_ASSERT_FALSE(chain.level(0, 2));
    TEST_ASSERT_FALSE(chain.level(0, 7));
    TEST_ASSERT_TRUE(chain.level(0, 8));
}

void test_tail_ok_only_when_all_tail_bytes_are_ff() {
    TEST_ASSERT_TRUE(chainOf(2, {0x00, 0x12, 0xff, 0xff}).tailOk());
    TEST_ASSERT_FALSE(chainOf(2, {0xff, 0xff, 0xff, 0xfe}).tailOk());
    TEST_ASSERT_FALSE(chainOf(2, {0xff, 0xff, 0x7f, 0xff}).tailOk());
}

void test_missing_chain_reads_all_zero_and_fails_tail() {
    TEST_ASSERT_FALSE(RawChain{4}.tailOk());
}

void test_prints_one_row_per_module_and_tail_byte() {
    StringOut out;
    printRawChain(chainOf(2, {0xff, 0xf7, 0xff, 0x00}), out);
    TEST_ASSERT_EQUAL_STRING("pin     12345678  hex\n"
                             "M1      11111111  ff\n"
                             "M2      11110111  f7\n"
                             "end+1   11111111  ff\n"
                             "end+2   00000000  00\n",
                             out.text.c_str());
}

void test_labels_two_digit_modules() {
    RawChain chain{11};
    StringOut out;
    printRawChain(chain, out);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.text.find("\nM11     00000000  00\nend+1 "));
}

void test_no_changes_print_nothing() {
    const RawChain chain = chainOf(2, {0x12, 0x34, 0xff, 0xff});
    StringOut out;
    printRawChanges(chain, chain, 5, out);
    TEST_ASSERT_TRUE(out.text.empty());
}

void test_prints_each_changed_pin_in_chain_order() {
    const RawChain before = chainOf(3, {0xff, 0xff, 0xff, 0xff, 0xff});
    const RawChain after = chainOf(3, {0xff, 0b1111'0110, 0xff, 0xff, 0xff});
    StringOut out;
    printRawChanges(before, after, 12345, out);
    TEST_ASSERT_EQUAL_STRING("12345 ms  M2 pin 5  1 -> 0\n"
                             "12345 ms  M2 pin 8  1 -> 0\n",
                             out.text.c_str());
}

void test_prints_release_and_tail_changes() {
    const RawChain before = chainOf(1, {0x7f, 0xff, 0xff});
    const RawChain after = chainOf(1, {0xff, 0xff, 0xfe});
    StringOut out;
    printRawChanges(before, after, 7, out);
    TEST_ASSERT_EQUAL_STRING("7 ms  M1 pin 1  0 -> 1\n"
                             "7 ms  end+2 pin 8  1 -> 0\n",
                             out.text.c_str());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_sizes_follow_module_count);
    RUN_TEST(test_module_count_is_capped_at_board_limit);
    RUN_TEST(test_pin_1_is_bit_7);
    RUN_TEST(test_tail_ok_only_when_all_tail_bytes_are_ff);
    RUN_TEST(test_missing_chain_reads_all_zero_and_fails_tail);
    RUN_TEST(test_prints_one_row_per_module_and_tail_byte);
    RUN_TEST(test_labels_two_digit_modules);
    RUN_TEST(test_no_changes_print_nothing);
    RUN_TEST(test_prints_each_changed_pin_in_chain_order);
    RUN_TEST(test_prints_release_and_tail_changes);
    return UNITY_END();
}
