#include <unity.h>

#include <string>

#include "../support/string_out.h"

namespace {

constexpr std::size_t kMaxText = TextOut::kFormatBufferSize - 1;

void test_print_writes_text_unchanged() {
    StringOut out;
    out.print("a\nb");
    TEST_ASSERT_EQUAL_STRING("a\nb", out.text.c_str());
    TEST_ASSERT_EQUAL_UINT32(0, out.formatErrorCount());
}

void test_printf_formats() {
    StringOut out;
    out.printf("%d-%s %5s|\n", 7, "ok", "r");
    TEST_ASSERT_EQUAL_STRING("7-ok     r|\n", out.text.c_str());
    TEST_ASSERT_EQUAL_UINT32(0, out.formatErrorCount());
}

void test_printf_of_exactly_max_length_is_not_an_error() {
    StringOut out;
    const std::string text(kMaxText, 'y');
    out.printf("%s", text.c_str());
    TEST_ASSERT_EQUAL_STRING(text.c_str(), out.text.c_str());
    TEST_ASSERT_EQUAL_UINT32(0, out.formatErrorCount());
}

void test_printf_cuts_overlong_output_and_counts_it() {
    StringOut out;
    const std::string text(kMaxText + 1, 'y');
    out.printf("%s", text.c_str());
    TEST_ASSERT_EQUAL(kMaxText, out.text.size());
    TEST_ASSERT_EQUAL('y', out.text.back());
    TEST_ASSERT_EQUAL_UINT32(1, out.formatErrorCount());
}

void test_cut_line_keeps_its_line_ending() {
    StringOut out;
    const std::string text(kMaxText + 10, 'y');
    out.printf("%s\n", text.c_str());
    out.print("next\n");
    TEST_ASSERT_EQUAL_STRING((std::string(kMaxText - 1, 'y') + "\nnext\n").c_str(), out.text.c_str());
    TEST_ASSERT_EQUAL_UINT32(1, out.formatErrorCount());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_print_writes_text_unchanged);
    RUN_TEST(test_printf_formats);
    RUN_TEST(test_printf_of_exactly_max_length_is_not_an_error);
    RUN_TEST(test_printf_cuts_overlong_output_and_counts_it);
    RUN_TEST(test_cut_line_keeps_its_line_ending);
    return UNITY_END();
}
