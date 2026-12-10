#include <unity.h>

#include "console_args.h"

namespace {

void test_number_decimal_and_hex() {
    TEST_ASSERT_EQUAL(42, *parseNumber("42"));
    TEST_ASSERT_EQUAL(0, *parseNumber("0"));
    TEST_ASSERT_EQUAL(-5, *parseNumber("-5"));
    TEST_ASSERT_EQUAL(0xe0, *parseNumber("0xe0"));
    TEST_ASSERT_EQUAL(0xE7, *parseNumber("0XE7"));
}

void test_number_rejects_anything_but_a_whole_number() {
    TEST_ASSERT_FALSE(parseNumber("").has_value());
    TEST_ASSERT_FALSE(parseNumber("x").has_value());
    TEST_ASSERT_FALSE(parseNumber("12us").has_value());
    TEST_ASSERT_FALSE(parseNumber("0x").has_value());
    TEST_ASSERT_FALSE(parseNumber("1.5").has_value());
}

void test_number_rejects_overflow() {
    TEST_ASSERT_FALSE(parseNumber("99999999999999999999999").has_value());
}

void test_on_off() {
    TEST_ASSERT_TRUE(*parseOnOff("on"));
    TEST_ASSERT_FALSE(*parseOnOff("off"));
    TEST_ASSERT_FALSE(parseOnOff("ON").has_value());
    TEST_ASSERT_FALSE(parseOnOff("1").has_value());
    TEST_ASSERT_FALSE(parseOnOff("").has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_number_decimal_and_hex);
    RUN_TEST(test_number_rejects_anything_but_a_whole_number);
    RUN_TEST(test_number_rejects_overflow);
    RUN_TEST(test_on_off);
    return UNITY_END();
}
