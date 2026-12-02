// Per-test watchdog and progress listener (see test_watchdog.hpp).

#include "support/test_watchdog.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include "support/thread_dump.hpp"

namespace quat::test {

namespace {

constexpr std::chrono::seconds k_max_test_timeout{86400};
// How long the thread dump may take before the process ends regardless.
constexpr std::chrono::seconds k_dump_grace{30};

using Clock = std::chrono::steady_clock;
using TestName = std::array<char, 512>;

// Watches one test at a time; owned by g_watchdog, driven by the listener.
class Watchdog {
public:
    explicit Watchdog(std::chrono::seconds limit) : limit_(limit) {}
    ~Watchdog() { stop(); }
    Watchdog(const Watchdog&) = delete;
    Watchdog& operator=(const Watchdog&) = delete;

    void start() {
        prepare_thread_dump();
        watcher_ = std::thread([this] { watch(); });
        reaper_ = std::thread([this] { reap(); });
    }

    void stop() {
        {
            const std::scoped_lock lock(mutex_);
            stopping_ = true;
        }
        wake_.notify_all();
        if (watcher_.joinable()) watcher_.join();
        if (reaper_.joinable()) reaper_.join();
    }

    // The test thread, as a test starts / ends.
    void begin(const TestName& name) {
        {
            const std::scoped_lock lock(mutex_);
            name_ = name;
            started_ = Clock::now();
            test_thread_ = current_thread_ref();
            running_ = true;
            ++generation_;
        }
        wake_.notify_all();
    }

    void end() {
        {
            const std::scoped_lock lock(mutex_);
            running_ = false;
        }
        wake_.notify_all();
    }

private:
    void watch() {
        watcher_id_.store(current_thread_ref().value, std::memory_order_relaxed);
        std::unique_lock lock(mutex_);
        for (;;) {
            wake_.wait(lock, [&] { return stopping_ || running_; });
            if (stopping_) return;
            const std::uint64_t generation = generation_;
            const Clock::time_point deadline = started_ + limit_;
            if (wake_.wait_until(lock, deadline, [&] {
                    return stopping_ || !running_ || generation_ != generation;
                })) {
                continue; // the test finished (or the next one started) in time
            }
            const TestName name = name_;
            const Clock::time_point started = started_;
            const ThreadRef hung = test_thread_;
            fired_ = true;
            lock.unlock();
            wake_.notify_all(); // the reaper starts the grace period
            report_and_exit(name, started, hung);
        }
    }

    // Ends the process if the dump itself hangs (it walks the stacks of
    // threads that may hold locks it needs).
    void reap() {
        reaper_id_.store(current_thread_ref().value, std::memory_order_relaxed);
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stopping_ || fired_; });
            if (!fired_) return;
        }
        std::this_thread::sleep_for(k_dump_grace);
        write_stderr("\n[  HUNG    ] the thread dump did not finish; ending the process\n");
        std::_Exit(k_watchdog_exit_code);
    }

    [[noreturn]] void report_and_exit(const TestName& name, Clock::time_point started,
                                      ThreadRef hung) const {
        const auto ran = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - started);
        print_stderr("\n[  HUNG    ] %s has run for %lld s (limit %lld s: QUAT_TEST_TIMEOUT or "
                     "--test-timeout)\n",
                     name.data(), static_cast<long long>(ran.count()),
                     static_cast<long long>(limit_.count()));
        dump_threads(hung, ThreadRef{watcher_id_.load(std::memory_order_relaxed)},
                     ThreadRef{reaper_id_.load(std::memory_order_relaxed)});
        print_stderr("[  HUNG    ] %s: ending the process (exit code %d)\n", name.data(),
                     k_watchdog_exit_code);
        // No exit handlers or static destructors: the hung test still owns
        // the state they would tear down.
        std::_Exit(k_watchdog_exit_code);
    }

    const std::chrono::seconds limit_;
    std::mutex                 mutex_;
    std::condition_variable    wake_;
    bool                       stopping_ = false; // guarded by mutex_
    bool                       running_ = false;  // guarded by mutex_
    bool                       fired_ = false;    // guarded by mutex_
    std::uint64_t              generation_ = 0;   // guarded by mutex_
    Clock::time_point          started_{};        // guarded by mutex_
    TestName                   name_{};           // guarded by mutex_
    ThreadRef                  test_thread_{};    // guarded by mutex_
    std::atomic<std::uint64_t> watcher_id_{0};
    std::atomic<std::uint64_t> reaper_id_{0};
    std::thread                watcher_;
    std::thread                reaper_;
};

std::unique_ptr<Watchdog> g_watchdog;

// Arms the watchdog for every step GoogleTest runs: each test, and the
// set-up / tear-down around it (global environments, suite fixtures).
class WatchdogListener final : public testing::EmptyTestEventListener {
public:
    WatchdogListener(Watchdog* watchdog, bool progress) : watchdog_(watchdog), progress_(progress) {}

    void OnEnvironmentsSetUpStart(const testing::UnitTest& /*unit*/) override {
        arm("(global set-up)");
    }
    void OnEnvironmentsSetUpEnd(const testing::UnitTest& /*unit*/) override { disarm(); }

    void OnTestSuiteStart(const testing::TestSuite& suite) override {
        TestName name{};
        std::snprintf(name.data(), name.size(), "%s (suite set-up)", suite.name());
        arm(name);
    }

    void OnTestStart(const testing::TestInfo& info) override {
        TestName name{};
        std::snprintf(name.data(), name.size(), "%s.%s", info.test_suite_name(), info.name());
        if (progress_) print_stderr("[ RUN      ] %s\n", name.data());
        arm(name);
    }

    // Until the next test starts or the suite ends: the suite's tear-down.
    void OnTestEnd(const testing::TestInfo& info) override {
        TestName name{};
        std::snprintf(name.data(), name.size(), "%s (suite tear-down, after %s)",
                      info.test_suite_name(), info.name());
        arm(name);
    }

    void OnTestSuiteEnd(const testing::TestSuite& /*suite*/) override { disarm(); }

    void OnEnvironmentsTearDownStart(const testing::UnitTest& /*unit*/) override {
        arm("(global tear-down)");
    }
    void OnEnvironmentsTearDownEnd(const testing::UnitTest& /*unit*/) override { disarm(); }

private:
    void arm(const char* step) {
        TestName name{};
        std::snprintf(name.data(), name.size(), "%s", step);
        arm(name);
    }
    void arm(const TestName& name) {
        if (watchdog_ != nullptr) watchdog_->begin(name);
    }
    void disarm() {
        if (watchdog_ != nullptr) watchdog_->end();
    }

    Watchdog* watchdog_;
    bool      progress_;
};

[[nodiscard]] bool flag_value(std::string_view text) {
    return !text.empty() && text != "0";
}

} // namespace

std::optional<std::chrono::seconds> parse_test_timeout(std::string_view text) {
    long long seconds = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, seconds);
    if (text.empty() || ec != std::errc{} || ptr != end || seconds < 0 ||
        seconds > k_max_test_timeout.count()) {
        return std::nullopt;
    }
    return std::chrono::seconds(seconds);
}

WatchdogConfig watchdog_config_from(int argc, char** argv) {
    WatchdogConfig config;
    const auto apply_timeout = [&](std::string_view text, const char* from) {
        if (const auto limit = parse_test_timeout(text)) {
            config.limit = *limit;
        } else {
            print_stderr("%s: '%.*s' is not a whole number of seconds (0 to %lld); keeping %lld s\n",
                         from, static_cast<int>(text.size()), text.data(),
                         static_cast<long long>(k_max_test_timeout.count()),
                         static_cast<long long>(config.limit.count()));
        }
    };
    if (const char* env = std::getenv("QUAT_TEST_TIMEOUT")) apply_timeout(env, "QUAT_TEST_TIMEOUT");
    if (const char* env = std::getenv("QUAT_TEST_PROGRESS")) config.progress = flag_value(env);
    constexpr std::string_view k_timeout_flag = "--test-timeout=";
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg.starts_with(k_timeout_flag)) {
            apply_timeout(arg.substr(k_timeout_flag.size()), "--test-timeout");
        } else if (arg == "--test-progress") {
            config.progress = true;
        }
    }
    return config;
}

void install_test_watchdog(const WatchdogConfig& config) {
    if (config.limit.count() > 0 && g_watchdog == nullptr) {
        g_watchdog = std::make_unique<Watchdog>(config.limit);
        g_watchdog->start();
    }
    if (g_watchdog == nullptr && !config.progress) return;
    // GoogleTest's listener list takes ownership of a raw pointer.
    testing::UnitTest::GetInstance()->listeners().Append(
        std::make_unique<WatchdogListener>(g_watchdog.get(), config.progress).release());
}

void watch_step(const char* name) {
    if (g_watchdog == nullptr) return;
    TestName step{};
    std::snprintf(step.data(), step.size(), "%s", name);
    g_watchdog->begin(step);
}

void end_step() {
    if (g_watchdog != nullptr) g_watchdog->end();
}

void stop_test_watchdog() {
    if (g_watchdog == nullptr) return;
    g_watchdog->stop();
}

} // namespace quat::test
