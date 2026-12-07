#include <unity.h>

#include <string>

#include "console_line.h"

namespace {

using Result = ConsoleLine::Result;

// Feeds all of `input`; returns the result of the last byte.
Result feedAll(ConsoleLine& line, const std::string& input) {
    Result result = Result::Pending;
    for (char c : input) {
        result = line.feed(c);
    }
    return result;
}

std::string joined(const ConsoleLine& line) {
    std::string s;
    for (const char* token : line.tokens()) {
        s += '[';
        s += token;
        s += ']';
    }
    return s;
}

void test_splits_tokens_on_spaces() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "  set   x 12 \n"));
    TEST_ASSERT_EQUAL_STRING("[set][x][12]", joined(line).c_str());
}

void test_cr_lf_and_crlf_each_give_one_line() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "a\r"));
    TEST_ASSERT_EQUAL_STRING("[a]", joined(line).c_str());
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "b\n"));
    TEST_ASSERT_EQUAL_STRING("[b]", joined(line).c_str());

    std::string lines;
    for (char c : std::string("c\r\nd\r\n")) {
        if (line.feed(c) == Result::Line) {
            lines += joined(line);
        }
    }
    TEST_ASSERT_EQUAL_STRING("[c][d]", lines.c_str());
}

void test_empty_and_blank_lines_are_skipped() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Pending, feedAll(line, "\n"));
    TEST_ASSERT_EQUAL(Result::Pending, feedAll(line, "    \r\n"));
    TEST_ASSERT_EQUAL(0u, line.tokens().size());
}

void test_backspace_and_delete_edit() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "helq\bp\n"));
    TEST_ASSERT_EQUAL_STRING("[help]", joined(line).c_str());
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "rawx\x7f\n"));
    TEST_ASSERT_EQUAL_STRING("[raw]", joined(line).c_str());
}

void test_backspace_on_empty_line_is_harmless() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "\b\b\bok\n"));
    TEST_ASSERT_EQUAL_STRING("[ok]", joined(line).c_str());
}

void test_non_printable_bytes_are_ignored() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, std::string("s\x01t\xffo\x1bp\n")));
    TEST_ASSERT_EQUAL_STRING("[stop]", joined(line).c_str());
}

void test_line_of_only_control_bytes_is_skipped() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Pending, feedAll(line, "\x01\x02\x1b\n"));
}

void test_tab_separates_tokens() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "set\tx \t 1\n"));
    TEST_ASSERT_EQUAL_STRING("[set][x][1]", joined(line).c_str());
}

void test_line_erased_to_empty_is_skipped() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Pending, feedAll(line, "ab\b\b\n"));
}

void test_crlf_after_too_long_line_reports_once() {
    ConsoleLine line;
    feedAll(line, std::string(ConsoleLine::kMaxLength + 1, 'x'));
    TEST_ASSERT_EQUAL(Result::TooLong, line.feed('\r'));
    TEST_ASSERT_EQUAL(Result::Pending, line.feed('\n'));
}

void test_line_at_max_length_is_accepted() {
    ConsoleLine line;
    const std::string text(ConsoleLine::kMaxLength, 'x');
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, text + "\n"));
    TEST_ASSERT_EQUAL_STRING(text.c_str(), line.tokens()[0]);
}

void test_too_long_line_is_discarded_and_next_line_works() {
    ConsoleLine line;
    const std::string text(ConsoleLine::kMaxLength + 1, 'x');
    TEST_ASSERT_EQUAL(Result::TooLong, feedAll(line, text + "\n"));
    TEST_ASSERT_EQUAL(0u, line.tokens().size());
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "stats\n"));
    TEST_ASSERT_EQUAL_STRING("[stats]", joined(line).c_str());
}

void test_backspace_does_not_rescue_a_too_long_line() {
    ConsoleLine line;
    const std::string text(ConsoleLine::kMaxLength + 1, 'x');
    TEST_ASSERT_EQUAL(Result::TooLong, feedAll(line, text + "\b\n"));
}

void test_max_tokens_is_accepted() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "1 2 3 4 5 6 7 8\n"));
    TEST_ASSERT_EQUAL(ConsoleLine::kMaxTokens, line.tokens().size());
}

void test_too_many_tokens_is_discarded_and_next_line_works() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::TooManyTokens, feedAll(line, "1 2 3 4 5 6 7 8 9\n"));
    TEST_ASSERT_EQUAL(0u, line.tokens().size());
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "a b\n"));
    TEST_ASSERT_EQUAL_STRING("[a][b]", joined(line).c_str());
}

void test_tokens_are_cleared_by_the_next_byte() {
    ConsoleLine line;
    TEST_ASSERT_EQUAL(Result::Line, feedAll(line, "a\n"));
    line.feed('b');
    TEST_ASSERT_EQUAL(0u, line.tokens().size());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_splits_tokens_on_spaces);
    RUN_TEST(test_cr_lf_and_crlf_each_give_one_line);
    RUN_TEST(test_empty_and_blank_lines_are_skipped);
    RUN_TEST(test_backspace_and_delete_edit);
    RUN_TEST(test_backspace_on_empty_line_is_harmless);
    RUN_TEST(test_non_printable_bytes_are_ignored);
    RUN_TEST(test_line_of_only_control_bytes_is_skipped);
    RUN_TEST(test_tab_separates_tokens);
    RUN_TEST(test_line_erased_to_empty_is_skipped);
    RUN_TEST(test_crlf_after_too_long_line_reports_once);
    RUN_TEST(test_line_at_max_length_is_accepted);
    RUN_TEST(test_too_long_line_is_discarded_and_next_line_works);
    RUN_TEST(test_backspace_does_not_rescue_a_too_long_line);
    RUN_TEST(test_max_tokens_is_accepted);
    RUN_TEST(test_too_many_tokens_is_discarded_and_next_line_works);
    RUN_TEST(test_tokens_are_cleared_by_the_next_byte);
    return UNITY_END();
}
