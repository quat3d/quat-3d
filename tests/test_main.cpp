// engine_tests entry point (GoogleTest).
//
//   engine_tests                          all tests (GPU tests skip without a device)
//   engine_tests --gtest_filter='-Gpu*'   CPU tests only
//   engine_tests --gtest_filter='Gpu*'    GPU tests only
//   engine_tests --require-gpu            fail GPU tests instead of skipping them
//   engine_tests --validation             GPU tests under the Khronos validation layer
//   engine_tests --sync-validation        ... plus its synchronization validation (hazards)
//   engine_tests --test-timeout=<s>       per-test watchdog limit (default 300, 0: off)
//   engine_tests --test-progress          name each test on stderr as it starts
//
// QUAT_REQUIRE_GPU=1 / QUAT_VALIDATION=1 / QUAT_SYNC_VALIDATION=1 / QUAT_TEST_TIMEOUT=<s> /
// QUAT_TEST_PROGRESS=1 do the same as the flags (CI). The watchdog
// (support/test_watchdog.hpp) ends a hung run with the test's name and every
// thread's stack instead of leaving it to ctest's timeout.

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <gtest/gtest.h>

#include "engine/core/crash_report.hpp"
#include "support/gpu_context.hpp"
#include "support/test_watchdog.hpp"

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv); // strips --gtest_* flags

    quat::test::GpuOptions& options = quat::test::gpu_options();
    options.require_gpu = std::getenv("QUAT_REQUIRE_GPU") != nullptr;
    options.validation = std::getenv("QUAT_VALIDATION") != nullptr;
    options.sync_validation = std::getenv("QUAT_SYNC_VALIDATION") != nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--require-gpu") == 0) {
            options.require_gpu = true;
        } else if (std::strcmp(argv[i], "--validation") == 0) {
            options.validation = true;
        } else if (std::strcmp(argv[i], "--sync-validation") == 0) {
            options.sync_validation = true;
        }
    }

    // Synchronization validation runs inside the validation layer.
    options.validation = options.validation || options.sync_validation;

    // TEMPORARY (#620 diagnostic): a crash report with a stack for the Windows run.
    if (const char* dir = std::getenv("QUAT_DIAG_CRASH_DIR")) {
        engine::core::CrashReportConfig config;
        config.directory = dir;
        config.build_id = "engine_tests diag";
        (void)engine::core::install_crash_handler(config);
    }
    quat::test::install_test_watchdog(quat::test::watchdog_config_from(argc, argv));
    const int result = RUN_ALL_TESTS();
    // Destroying the device reports leaked objects; those messages arrive
    // after the last test, so they fail the run here. It waits on the device,
    // so it is watched like a test.
    quat::test::watch_step("(GPU context shutdown)");
    quat::test::shutdown_gpu_context();
    quat::test::end_step();
    quat::test::stop_test_watchdog();
    if (const std::size_t errors = quat::test::validation_errors_outside_tests(); errors > 0) {
        std::fprintf(stderr, "%zu Vulkan validation error(s) outside any test\n", errors);
        return 1;
    }
    return result;
}
