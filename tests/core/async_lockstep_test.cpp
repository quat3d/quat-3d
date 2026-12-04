// Lockstep for asynchronous jobs in reproducible runs (#529): a result is
// consumed on a fixed poll after submission whatever the worker's speed, so
// the frame a result lands on does not depend on wall-clock timing.

#include <chrono>
#include <cstdint>
#include <future>
#include <thread>

#include <gtest/gtest.h>

#include "engine/core/async_lockstep.hpp"

namespace {

using engine::core::async_lockstep_polls;
using engine::core::async_result_ready;
using engine::core::set_async_lockstep;

// Restores the process-wide mode a test changed.
class LockstepScope {
public:
    explicit LockstepScope(bool on) : before_(engine::core::async_lockstep()) { set_async_lockstep(on); }
    ~LockstepScope() { set_async_lockstep(before_); }
    LockstepScope(const LockstepScope&) = delete;
    LockstepScope& operator=(const LockstepScope&) = delete;

private:
    bool before_;
};

std::future<int> finished_job() {
    std::promise<int> p;
    p.set_value(7);
    return p.get_future();
}

std::future<int> slow_job(std::chrono::milliseconds how_long) {
    return std::async(std::launch::async, [how_long] {
        std::this_thread::sleep_for(how_long);
        return 7;
    });
}

// The 1-based poll on which `job` is consumed, polling at most `limit` times.
std::uint32_t consumed_on_poll(const std::future<int>& job, std::uint32_t limit = 10) {
    std::uint32_t polls = 0;
    for (std::uint32_t call = 1; call <= limit; ++call) {
        if (async_result_ready(job, polls)) return call;
    }
    return 0;
}

TEST(AsyncLockstep, FreeRunningTakesAFinishedResultAtOnce) {
    const LockstepScope off(false);
    const std::future<int> job = finished_job();
    EXPECT_EQ(consumed_on_poll(job), 1U);
}

TEST(AsyncLockstep, FreeRunningNeverBlocksOnAnUnfinishedJob) {
    const LockstepScope off(false);
    std::promise<int> never;
    const std::future<int> job = never.get_future();
    const auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(consumed_on_poll(job, 5), 0U);
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(200));
    never.set_value(1); // lets the future's owner finish cleanly
}

TEST(AsyncLockstep, ALockstepResultIsConsumedOnTheSamePollWhateverTheWorkerSpeed) {
    const LockstepScope on(true);
    // A job that has long finished, one that finishes within a poll or two,
    // and a slow one: all land on the same poll.
    const std::future<int> done = finished_job();
    const std::future<int> quick = slow_job(std::chrono::milliseconds(1));
    std::future<int> slow = slow_job(std::chrono::milliseconds(150));
    EXPECT_EQ(consumed_on_poll(done), async_lockstep_polls);
    EXPECT_EQ(consumed_on_poll(quick), async_lockstep_polls);
    EXPECT_EQ(consumed_on_poll(slow), async_lockstep_polls);
    EXPECT_EQ(slow.get(), 7) << "the result was waited for, not dropped";
}

TEST(AsyncLockstep, AnInvalidFutureIsNeverReady) {
    for (const bool lockstep : {false, true}) {
        const LockstepScope scope(lockstep);
        const std::future<int> none;
        EXPECT_EQ(consumed_on_poll(none, 5), 0U);
    }
}

TEST(AsyncLockstep, ReproducibleRunsAreTheOnlyOnesThatTurnItOn) {
    // The default is free-running: normal play never blocks on a worker.
    EXPECT_FALSE(engine::core::async_lockstep());
}

} // namespace
