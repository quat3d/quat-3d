// The per-test watchdog (issue #361): a hung test ends the run with its name
// and the threads' stacks, instead of waiting out ctest's timeout silently.
//
// The hang itself runs in a child engine_tests (this executable), so the
// watchdog's _Exit ends the child, not this run.

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/child_process.hpp"
#include "support/scoped_env.hpp"
#include "support/test_watchdog.hpp"
#include "support/thread_dump.hpp"

namespace {

using namespace std::chrono_literals;
using quat::test::parse_test_timeout;
using quat::test::watchdog_config_from;

constexpr const char* k_hang_env = "QUAT_TEST_WATCHDOG_HANG";

// Runs this executable on one test with extra arguments; nullopt when it
// could not be started or did not end within a minute.
[[nodiscard]] std::optional<engine::core::ProcessResult>
run_self(const std::string& filter, std::vector<std::string> extra) {
    const std::optional<std::filesystem::path> self = engine::core::current_executable_path();
    if (!self) return std::nullopt;
    std::vector<std::string> args{"--gtest_filter=" + filter, "--gtest_brief=1"};
    args.insert(args.end(), extra.begin(), extra.end());
    engine::core::ProcessOptions options;
    options.timeout = 60s;
    auto result = engine::core::run_process(*self, args, options);
    if (!result) {
        ADD_FAILURE() << result.error().message;
        return std::nullopt;
    }
    return *result;
}

[[nodiscard]] bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

TEST(TestWatchdog, ParsesWholeSeconds) {
    EXPECT_EQ(parse_test_timeout("120"), 120s);
    EXPECT_EQ(parse_test_timeout("0"), 0s);
    EXPECT_EQ(parse_test_timeout("86400"), 86400s);
    for (const char* bad : {"", "-1", "12s", "1.5", "1e3", " 5", "86401", "99999999999999999999"}) {
        EXPECT_EQ(parse_test_timeout(bad), std::nullopt) << "'" << bad << "'";
    }
}

TEST(TestWatchdog, FlagsOverrideTheEnvironment) {
    const quat::test::ScopedEnv timeout("QUAT_TEST_TIMEOUT", "9");
    const quat::test::ScopedEnv progress("QUAT_TEST_PROGRESS", "0");
    std::string a0 = "engine_tests";
    std::string a1 = "--test-timeout=7";
    std::string a2 = "--test-progress";
    char* argv[] = {a0.data(), a1.data(), a2.data()};
    const quat::test::WatchdogConfig flags = watchdog_config_from(3, argv);
    EXPECT_EQ(flags.limit, 7s);
    EXPECT_TRUE(flags.progress);

    const quat::test::WatchdogConfig env = watchdog_config_from(1, argv);
    EXPECT_EQ(env.limit, 9s);
    EXPECT_FALSE(env.progress);
}

TEST(TestWatchdog, MalformedValuesKeepTheDefault) {
    const quat::test::ScopedEnv timeout("QUAT_TEST_TIMEOUT", "soon");
    std::string a0 = "engine_tests";
    std::string a1 = "--test-timeout=-3";
    char* argv[] = {a0.data(), a1.data()};
    EXPECT_EQ(watchdog_config_from(2, argv).limit, quat::test::k_default_test_timeout);
}

// The hang the parent test below provokes: the test thread joins a worker
// that waits for a signal nobody sends (the shape of issue #361's hang).
TEST(TestWatchdogSelfTest, HangsWhenAsked) {
    const char* hang = std::getenv(k_hang_env);
    if (hang == nullptr || (std::string_view(hang) != "test" && std::string_view(hang) != "lock")) {
        GTEST_SKIP() << "run by TestWatchdog.NamesAndEndsAHungTest";
    }
#if !defined(_WIN32)
    // A stack-dump handler stuck holding the print lock (#370).
    if (std::string_view(hang) == "lock") quat::test::hold_dump_print_lock_for_test();
#endif
    std::promise<void> never;
    std::thread worker([done = never.get_future()] { done.wait(); });
    worker.join(); // never returns: the watchdog ends the process
}

TEST(TestWatchdogSelfTest, Passes) {
    SUCCEED();
}

// A suite whose set-up hangs when asked: the watchdog covers fixture set-up,
// not only test bodies.
class TestWatchdogSuiteSelfTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        const char* hang = std::getenv(k_hang_env);
        if (hang == nullptr || std::string_view(hang) != "suite") return;
        std::promise<void> never;
        never.get_future().wait(); // never returns: the watchdog ends the process
    }
};

TEST_F(TestWatchdogSuiteSelfTest, Runs) {
    SUCCEED();
}

TEST(TestWatchdog, NamesAndEndsAHungTest) {
    const quat::test::ScopedEnv hang(k_hang_env, "test");
    const auto start = std::chrono::steady_clock::now();
    const auto run = run_self("TestWatchdogSelfTest.HangsWhenAsked", {"--test-timeout=1"});
    ASSERT_TRUE(run.has_value());
    EXPECT_LT(std::chrono::steady_clock::now() - start, 45s);
    EXPECT_FALSE(run->signaled) << run->output;
    EXPECT_EQ(run->exit_code, quat::test::k_watchdog_exit_code) << run->output;
    const std::string& out = run->output;
    EXPECT_TRUE(contains(out, "[  HUNG    ] TestWatchdogSelfTest.HangsWhenAsked has run for")) << out;
    EXPECT_TRUE(contains(out, "(the test)")) << out;
    EXPECT_TRUE(contains(out, "TestWatchdogSelfTest.HangsWhenAsked: ending the process")) << out;
#if defined(_WIN32) || defined(__linux__)
    // Every thread is listed: the test's, its worker and the watchdog's two.
    EXPECT_TRUE(contains(out, "(watchdog)")) << out;
#endif
}

TEST(TestWatchdog, NamesAHungSuiteSetUp) {
    const quat::test::ScopedEnv hang(k_hang_env, "suite");
    const auto run = run_self("TestWatchdogSuiteSelfTest.*", {"--test-timeout=1"});
    ASSERT_TRUE(run.has_value());
    EXPECT_EQ(run->exit_code, quat::test::k_watchdog_exit_code) << run->output;
    EXPECT_TRUE(contains(run->output, "[  HUNG    ] TestWatchdogSuiteSelfTest (suite set-up) has run for"))
        << run->output;
}

TEST(TestWatchdog, ProgressNamesEachTestOnStderr) {
    // --gtest_brief=1 keeps GoogleTest's own "[ RUN ]" lines off stdout.
    const auto run = run_self("TestWatchdogSelfTest.Passes", {"--test-progress", "--test-timeout=60"});
    ASSERT_TRUE(run.has_value());
    EXPECT_EQ(run->exit_code, 0) << run->output;
    EXPECT_TRUE(contains(run->output, "[ RUN      ] TestWatchdogSelfTest.Passes")) << run->output;
    EXPECT_FALSE(contains(run->output, "HUNG")) << run->output;
}

} // namespace

#if defined(__linux__)
// #370: a handler stuck holding the print lock must not cost the other
// threads their stacks: the wait is bounded and they print without it.
TEST(TestWatchdog, StackDumpSurvivesAStuckPrintLock) {
    const quat::test::ScopedEnv hang(k_hang_env, "lock");
    const auto run = run_self("TestWatchdogSelfTest.HangsWhenAsked", {"--test-timeout=1"});
    ASSERT_TRUE(run.has_value());
    EXPECT_EQ(run->exit_code, quat::test::k_watchdog_exit_code) << run->output;
    const std::string& out = run->output;
    EXPECT_TRUE(contains(out, "--- stack of thread")) << out;
    EXPECT_FALSE(contains(out, "(no stack")) << out;
}
#endif
