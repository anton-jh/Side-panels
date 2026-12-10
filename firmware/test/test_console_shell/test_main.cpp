#include <unity.h>

#include <string>

#include "../support/string_out.h"
#include "console_shell.h"

namespace {

struct Echo {
    void run(CommandArgs args, TextOut& out) {
        for (const char* arg : args) {
            out.printf("<%s>", arg);
        }
        out.print("\n");
    }
};

void feedAll(ConsoleShell& shell, const std::string& input, TextOut& out) {
    for (char c : input) {
        shell.feed(c, out);
    }
}

std::string stats(const ConsoleShell& shell) {
    StringOut out;
    shell.printStats(out);
    return out.text;
}

bool hasStat(const ConsoleShell& shell, const char* line) {
    return stats(shell).find(line) != std::string::npos;
}

void test_runs_command_with_args() {
    ConsoleShell shell;
    Echo echo;
    shell.add<&Echo::run>("echo", "repeat", echo);
    StringOut out;
    feedAll(shell, "echo a b\r\n", out);
    TEST_ASSERT_EQUAL_STRING("<echo><a><b>\n", out.text.c_str());
}

void test_unknown_command_is_reported_and_counted() {
    ConsoleShell shell;
    StringOut out;
    feedAll(shell, "nope x\n", out);
    TEST_ASSERT_EQUAL_STRING("error: unknown command: nope\n", out.text.c_str());
    TEST_ASSERT_TRUE(hasStat(shell, "console_unknown    1\n"));
}

void test_too_long_line_is_reported_once_and_counted() {
    ConsoleShell shell;
    StringOut out;
    feedAll(shell, std::string(ConsoleLine::kMaxLength + 5, 'x') + "\r\n", out);
    TEST_ASSERT_EQUAL_STRING("error: line too long\n", out.text.c_str());
    TEST_ASSERT_TRUE(hasStat(shell, "console_too_long   1\n"));
}

void test_too_many_arguments_is_reported_and_counted() {
    ConsoleShell shell;
    Echo echo;
    shell.add<&Echo::run>("echo", "", echo);
    StringOut out;
    feedAll(shell, "echo 1 2 3 4 5 6 7 8\n", out);
    TEST_ASSERT_EQUAL_STRING("error: too many arguments\n", out.text.c_str());
    TEST_ASSERT_TRUE(hasStat(shell, "console_too_many   1\n"));
}

void test_works_again_after_errors() {
    ConsoleShell shell;
    Echo echo;
    shell.add<&Echo::run>("echo", "", echo);
    StringOut out;
    feedAll(shell, std::string(200, 'x') + "\nbad\necho ok\n", out);
    TEST_ASSERT_EQUAL_STRING(
        "error: line too long\nerror: unknown command: bad\n<echo><ok>\n", out.text.c_str());
}

void test_blank_lines_print_nothing() {
    ConsoleShell shell;
    StringOut out;
    feedAll(shell, "\r\n   \n\x01\n", out);
    TEST_ASSERT_TRUE(out.text.empty());
    TEST_ASSERT_TRUE(hasStat(shell, "console_unknown    0\n"));
}

void test_rejected_registration_is_counted() {
    ConsoleShell shell;
    Echo echo;
    TEST_ASSERT_TRUE(shell.add<&Echo::run>("echo", "", echo));
    TEST_ASSERT_FALSE(shell.add<&Echo::run>("echo", "", echo));
    TEST_ASSERT_TRUE(hasStat(shell, "console_rejected   1\n"));
}

struct CountingWatch final : ConsoleWatch {
    int polls = 0;
    void poll(TextOut& out) override {
        ++polls;
        out.print("tick\n");
    }
};

struct WatchStarter {
    ConsoleShell* shell;
    CountingWatch* watch;
    void run(CommandArgs, TextOut& out) {
        out.print("start\n");
        shell->startWatch(*watch);
    }
};

struct WatchFixture {
    ConsoleShell shell;
    CountingWatch watch;
    WatchStarter starter{&shell, &watch};
    Echo echo;
    StringOut out;

    WatchFixture() {
        shell.add<&WatchStarter::run>("watch", "", starter);
        shell.add<&Echo::run>("echo", "", echo);
    }
};

void test_watch_is_polled_until_enter() {
    WatchFixture f;
    feedAll(f.shell, "watch\n", f.out);
    f.shell.pollWatch(f.out);
    f.shell.pollWatch(f.out);
    feedAll(f.shell, "\n", f.out);
    f.shell.pollWatch(f.out);
    TEST_ASSERT_EQUAL(2, f.watch.polls);
    TEST_ASSERT_EQUAL_STRING("start\ntick\ntick\nstopped\n", f.out.text.c_str());
}

void test_crlf_that_starts_a_watch_does_not_stop_it() {
    WatchFixture f;
    feedAll(f.shell, "watch\r\n", f.out);
    f.shell.pollWatch(f.out);
    TEST_ASSERT_EQUAL(1, f.watch.polls);
    feedAll(f.shell, "\r\n", f.out);
    f.shell.pollWatch(f.out);
    TEST_ASSERT_EQUAL(1, f.watch.polls);
    TEST_ASSERT_EQUAL_STRING("start\ntick\nstopped\n", f.out.text.c_str());
}

void test_carriage_return_alone_stops_a_watch() {
    WatchFixture f;
    feedAll(f.shell, "watch\r", f.out);
    feedAll(f.shell, "\r", f.out);
    f.shell.pollWatch(f.out);
    TEST_ASSERT_EQUAL(0, f.watch.polls);
    TEST_ASSERT_EQUAL_STRING("start\nstopped\n", f.out.text.c_str());
}

void test_text_typed_during_a_watch_is_discarded() {
    WatchFixture f;
    feedAll(f.shell, "watch\necho lost\necho kept\n", f.out);
    TEST_ASSERT_EQUAL_STRING("start\nstopped\n<echo><kept>\n", f.out.text.c_str());
    TEST_ASSERT_TRUE(hasStat(f.shell, "console_unknown    0\n"));
}

void test_poll_without_watch_does_nothing() {
    WatchFixture f;
    f.shell.pollWatch(f.out);
    TEST_ASSERT_EQUAL(0, f.watch.polls);
    TEST_ASSERT_TRUE(f.out.text.empty());
}

void test_help_lists_commands() {
    ConsoleShell shell;
    Echo echo;
    shell.add<&Echo::run>("echo", "repeat", echo);
    StringOut out;
    shell.printHelp(out);
    TEST_ASSERT_EQUAL_STRING("echo       repeat\n", out.text.c_str());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_runs_command_with_args);
    RUN_TEST(test_unknown_command_is_reported_and_counted);
    RUN_TEST(test_too_long_line_is_reported_once_and_counted);
    RUN_TEST(test_too_many_arguments_is_reported_and_counted);
    RUN_TEST(test_works_again_after_errors);
    RUN_TEST(test_blank_lines_print_nothing);
    RUN_TEST(test_rejected_registration_is_counted);
    RUN_TEST(test_help_lists_commands);
    RUN_TEST(test_watch_is_polled_until_enter);
    RUN_TEST(test_crlf_that_starts_a_watch_does_not_stop_it);
    RUN_TEST(test_carriage_return_alone_stops_a_watch);
    RUN_TEST(test_text_typed_during_a_watch_is_discarded);
    RUN_TEST(test_poll_without_watch_does_nothing);
    return UNITY_END();
}
