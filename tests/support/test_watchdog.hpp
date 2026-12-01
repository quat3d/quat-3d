#pragma once

// Per-test watchdog for engine_tests (issue #361).
//
// A hung test used to sit silent until ctest's 900 s timeout, and with
// GTEST_BRIEF (and stdout buffered in a pipe) nothing said which test it was.
// The watchdog bounds every test and every set-up / tear-down step around
// it: past the limit it prints the step's name, how long it has run and
// every thread's stack (support/thread_dump.hpp), then ends the process with
// exit code 124 (as `timeout` does).
//
//   QUAT_TEST_TIMEOUT=<s> / --test-timeout=<s>   per-test limit (default 300;
//                                                0 turns the watchdog off)
//   QUAT_TEST_PROGRESS=1 / --test-progress       print "[ RUN      ] Suite.Name"
//                                                to stderr, flushed, as each
//                                                test starts (CI: crashes and
//                                                hangs name their test)

#include <chrono>
#include <optional>
#include <string_view>

namespace quat::test {

// 300 s: ~5x the slowest CPU test measured on CI (MountainScene.FileDecodesStrictly,
// 63 s on macOS; Windows <= 15 s), still well under ctest's 900 s. CI gives the
// GPU steps an explicit, larger limit (.github/workflows/ci.yml).
inline constexpr std::chrono::seconds k_default_test_timeout{300};
inline constexpr int                  k_watchdog_exit_code = 124;

struct WatchdogConfig {
    std::chrono::seconds limit = k_default_test_timeout; // zero: no watchdog
    bool                 progress = false;
};

// A whole number of seconds ("0" .. "86400"); nullopt for anything else.
[[nodiscard]] std::optional<std::chrono::seconds> parse_test_timeout(std::string_view text);

// The configuration from QUAT_TEST_TIMEOUT / QUAT_TEST_PROGRESS, then the
// command line (--test-timeout=<s>, --test-progress), which wins. Malformed
// values are reported on stderr and leave the default.
[[nodiscard]] WatchdogConfig watchdog_config_from(int argc, char** argv);

// Appends the progress / watchdog listener to GoogleTest's listeners and starts
// the watchdog thread. Call once, after testing::InitGoogleTest.
void install_test_watchdog(const WatchdogConfig& config);

// Watches a step outside GoogleTest's own (e.g. the GPU context shutdown
// after RUN_ALL_TESTS) under `name`, until end_step().
void watch_step(const char* name);
void end_step();

// Stops and joins the watchdog threads (end of main).
void stop_test_watchdog();

} // namespace quat::test
