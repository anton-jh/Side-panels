#include <unity.h>

#include <array>
#include <string>

#include "../support/string_out.h"
#include "command_table.h"

namespace {

struct Recorder {
    int calls = 0;
    std::string lastArgs;

    void run(CommandArgs args, TextOut& out) {
        ++calls;
        lastArgs.clear();
        for (const char* arg : args) {
            lastArgs += arg;
            lastArgs += ' ';
        }
        out.print("ran\n");
    }

    void other(CommandArgs, TextOut& out) { out.print("other\n"); }
};

using Result = CommandTable::DispatchResult;

void test_dispatches_to_owner_with_all_args() {
    CommandTable table;
    Recorder recorder;
    TEST_ASSERT_TRUE(table.add<&Recorder::run>("run", "run it", recorder));

    StringOut out;
    const std::array<const char*, 3> args{"run", "a", "b"};
    TEST_ASSERT_EQUAL(Result::Done, table.dispatch(args, out));
    TEST_ASSERT_EQUAL(1, recorder.calls);
    TEST_ASSERT_EQUAL_STRING("run a b ", recorder.lastArgs.c_str());
    TEST_ASSERT_EQUAL_STRING("ran\n", out.text.c_str());
}

void test_picks_the_right_command_and_owner() {
    CommandTable table;
    Recorder first;
    Recorder second;
    table.add<&Recorder::run>("one", "", first);
    table.add<&Recorder::run>("two", "", second);
    table.add<&Recorder::other>("three", "", first);

    StringOut out;
    const std::array<const char*, 1> two{"two"};
    const std::array<const char*, 1> three{"three"};
    table.dispatch(two, out);
    table.dispatch(three, out);
    TEST_ASSERT_EQUAL(0, first.calls);
    TEST_ASSERT_EQUAL(1, second.calls);
    TEST_ASSERT_EQUAL_STRING("ran\nother\n", out.text.c_str());
}

void test_unknown_and_empty_commands() {
    CommandTable table;
    Recorder recorder;
    table.add<&Recorder::run>("run", "", recorder);

    StringOut out;
    const std::array<const char*, 1> unknown{"rum"};
    TEST_ASSERT_EQUAL(Result::Unknown, table.dispatch(unknown, out));
    TEST_ASSERT_EQUAL(Result::Unknown, table.dispatch(CommandArgs{}, out));
    TEST_ASSERT_EQUAL(0, recorder.calls);
    TEST_ASSERT_TRUE(out.text.empty());
}

void test_names_are_case_sensitive() {
    CommandTable table;
    Recorder recorder;
    table.add<&Recorder::run>("raw", "", recorder);
    StringOut out;
    const std::array<const char*, 1> upper{"RAW"};
    TEST_ASSERT_EQUAL(Result::Unknown, table.dispatch(upper, out));
}

void test_duplicate_name_is_rejected_and_counted() {
    CommandTable table;
    Recorder first;
    Recorder second;
    TEST_ASSERT_TRUE(table.add<&Recorder::run>("run", "", first));
    TEST_ASSERT_FALSE(table.add<&Recorder::run>("run", "", second));
    TEST_ASSERT_EQUAL_UINT32(1, table.rejectedCount());

    StringOut out;
    const std::array<const char*, 1> run{"run"};
    table.dispatch(run, out);
    TEST_ASSERT_EQUAL(1, first.calls);
    TEST_ASSERT_EQUAL(0, second.calls);
}

void test_full_table_rejects_and_counts() {
    static std::array<std::string, CommandTable::kMaxCommands + 2> names;
    CommandTable table;
    Recorder recorder;
    for (std::size_t i = 0; i < names.size(); ++i) {
        names[i] = "c" + std::to_string(i);
        const bool added = table.add<&Recorder::run>(names[i].c_str(), "", recorder);
        TEST_ASSERT_EQUAL(i < CommandTable::kMaxCommands, added);
    }
    TEST_ASSERT_EQUAL_UINT32(2, table.rejectedCount());

    StringOut out;
    const std::array<const char*, 1> last{names[CommandTable::kMaxCommands - 1].c_str()};
    TEST_ASSERT_EQUAL(Result::Done, table.dispatch(last, out));
    const std::array<const char*, 1> rejected{names[CommandTable::kMaxCommands].c_str()};
    TEST_ASSERT_EQUAL(Result::Unknown, table.dispatch(rejected, out));
}

void test_help_lists_commands_in_order() {
    CommandTable table;
    Recorder recorder;
    table.add<&Recorder::run>("help", "list commands", recorder);
    table.add<&Recorder::run>("stats", "counters", recorder);

    StringOut out;
    table.printHelp(out);
    TEST_ASSERT_EQUAL_STRING("help       list commands\nstats      counters\n", out.text.c_str());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_dispatches_to_owner_with_all_args);
    RUN_TEST(test_picks_the_right_command_and_owner);
    RUN_TEST(test_unknown_and_empty_commands);
    RUN_TEST(test_names_are_case_sensitive);
    RUN_TEST(test_duplicate_name_is_rejected_and_counted);
    RUN_TEST(test_full_table_rejects_and_counts);
    RUN_TEST(test_help_lists_commands_in_order);
    return UNITY_END();
}
