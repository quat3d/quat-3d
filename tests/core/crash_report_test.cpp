// Crash reports (ROADMAP A14.2, issue #329): a child engine_tests process
// installs the handler and crashes on purpose (a null write, or abort());
// the parent reads the report it left behind. Installing in the test process
// itself would change how every later test dies, so only the child does.

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/child_process.hpp"
#include "engine/core/crash_report.hpp"
#include "engine/core/env.hpp"
#include "engine/core/log.hpp"
#include "engine/core/utf8_path.hpp"
#include "support/scoped_env.hpp"
#include "support/temp_dir.hpp"

namespace {

using namespace std::chrono_literals;
namespace core = engine::core;
namespace fs = std::filesystem;

constexpr const char* k_crash_env = "QUAT_TEST_CRASH";         // "segv" or "abort"
constexpr const char* k_crash_dir_env = "QUAT_TEST_CRASH_DIR"; // where the child reports

[[nodiscard]] bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

// The crash the parent tests provoke. Skipped unless the parent asked.
TEST(CrashReportSelfTest, CrashesWhenAsked) {
    const std::optional<std::string> how = core::env_utf8(k_crash_env);
    const std::optional<fs::path> dir = core::env_path(k_crash_dir_env);
    if (!how || !dir) GTEST_SKIP() << "run by CrashReport.*";
    core::CrashReportConfig config;
    config.directory = *dir;
    config.build_id = "crash-test-build";
    config.keep = 3;
    ASSERT_TRUE(core::install_crash_handler(config).has_value());
    core::log_message(core::LogLevel::warn, "crashtest", "the last words before the crash");
    if (*how == "abort") std::abort();
    volatile int* null = nullptr;
    *null = 42; // never returns
}

struct Crash {
    core::ProcessResult result;
    std::string         report; // empty when none was written
    std::size_t         files = 0;
};

[[nodiscard]] std::optional<Crash> crash_child(const char* how, const fs::path& dir) {
    const quat::test::ScopedEnv crash(k_crash_env, how);
    const quat::test::ScopedEnv where(k_crash_dir_env, core::path_to_utf8(dir).c_str());
    const std::optional<fs::path> self = core::current_executable_path();
    if (!self) return std::nullopt;
    // gtest would catch the structured exception on Windows and report a
    // failed test instead of crashing.
    const std::vector<std::string> args{"--gtest_filter=CrashReportSelfTest.CrashesWhenAsked", "--gtest_brief=1",
                                        "--gtest_catch_exceptions=0"};
    core::ProcessOptions options;
    options.timeout = 60s;
    auto result = core::run_process(*self, args, options);
    if (!result) return std::nullopt;
    Crash out;
    out.result = std::move(*result);
    std::error_code ec;
    fs::path newest;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (core::path_to_utf8(it->path().filename()).starts_with("crash-")) {
            ++out.files;
            if (newest.empty() || it->path().filename() > newest.filename()) newest = it->path();
        }
    }
    if (!newest.empty()) {
        std::ifstream in(newest, std::ios::binary);
        out.report.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    return out;
}

// The parts every report has, in order.
void expect_report_shape(const std::string& r) {
    EXPECT_TRUE(r.starts_with("quat-3d crash report\ntime: ")) << r;
    EXPECT_TRUE(contains(r, "\nbuild: crash-test-build\n")) << r;
    const std::size_t stack = r.find("--- stack ---\n");
    const std::size_t log = r.find("--- log (last ");
    ASSERT_NE(stack, std::string::npos) << r;
    ASSERT_NE(log, std::string::npos) << r;
    EXPECT_LT(stack, log);
    // At least one frame between the two sections.
    EXPECT_GT(log - stack, std::string_view("--- stack ---\n").size() + 4) << r;
    EXPECT_TRUE(contains(r.substr(log), "[crashtest][warn] the last words before the crash")) << r;
    EXPECT_TRUE(r.ends_with("--- end ---\n")) << r;
}

TEST(CrashReport, ANullWriteLeavesAReport) {
    const quat::test::TempDir dir("crash_segv");
    // Older reports: installing with keep = 3 leaves the newest two of them.
    for (const char* old : {"crash-1000000001-1.txt", "crash-1000000002-1.txt", "crash-1000000003-1.txt",
                            "crash-1000000004-1.txt"}) {
        std::ofstream(dir.path() / old) << "old";
    }
    const auto crash = crash_child("segv", dir.path());
    ASSERT_TRUE(crash.has_value());
    EXPECT_FALSE(crash->result.succeeded()) << crash->result.output;
    const std::string& r = crash->report;
    ASSERT_FALSE(r.empty()) << "no report; child output:\n" << crash->result.output;
#if defined(_WIN32)
    EXPECT_TRUE(contains(r, "\nexception: EXCEPTION_ACCESS_VIOLATION (0xc0000005)\naddress: 0x0\n")) << r;
#else
    EXPECT_TRUE(contains(r, "\nsignal: SIGSEGV (") || contains(r, "\nsignal: SIGBUS (")) << r;
    EXPECT_TRUE(crash->result.signaled) << "the default action ends the process" << crash->result.output;
#endif
    expect_report_shape(r);
    EXPECT_TRUE(contains(crash->result.output, "[crash][error] ")) << crash->result.output;
    EXPECT_EQ(crash->files, 3U) << "pruned to keep = 3 (two old reports and the new one)";
    EXPECT_FALSE(fs::exists(dir.path() / "crash-1000000001-1.txt"));
    EXPECT_FALSE(fs::exists(dir.path() / "crash-1000000002-1.txt"));
}

TEST(CrashReport, AbortLeavesAReport) {
    const quat::test::TempDir dir("crash_abort");
    const auto crash = crash_child("abort", dir.path());
    ASSERT_TRUE(crash.has_value());
    EXPECT_FALSE(crash->result.succeeded()) << crash->result.output;
    const std::string& r = crash->report;
    ASSERT_FALSE(r.empty()) << "no report; child output:\n" << crash->result.output;
    EXPECT_TRUE(contains(r, "\nsignal: SIGABRT (")) << r;
    expect_report_shape(r);
    EXPECT_EQ(crash->files, 1U);
}

TEST(CrashReport, TheTailKeepsTheNewestLinesOnePerEntry) {
    for (int i = 0; i < 60; ++i) {
        core::crash_tail_note("tail", "", "line " + std::to_string(i) + "\nsecond line dropped");
    }
    core::crash_tail_note("tail", "error", std::string(1000, 'x'));
    const std::string tail = core::detail::crash_tail_text(3);
    EXPECT_TRUE(tail.starts_with("[tail] line 58\n[tail] line 59\n[tail][error] xxx")) << tail;
    EXPECT_FALSE(contains(tail, "second line")) << tail;
    EXPECT_LT(tail.size(), 600U) << "long lines are cut";
}

TEST(CrashReport, DefaultBuildIdNamesTheVersion) {
    EXPECT_TRUE(core::default_build_id().starts_with("quat3d ")) << core::default_build_id();
}

} // namespace
