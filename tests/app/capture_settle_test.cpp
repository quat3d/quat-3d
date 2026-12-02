// Capture settling (capture_settle.hpp, #408 / #409 / #215): a bounded
// capture holds its captured frame while asynchronous work is pending, up
// to a wall-clock limit, and reports the wait next to the screenshot.

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <sstream>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "app/capture_settle.hpp"
#include "support/temp_dir.hpp"

namespace {

using quat::app::CaptureSettle;
using Step = CaptureSettle::Step;

constexpr std::array<std::string_view, 0> k_idle{};
constexpr std::array<std::string_view, 2> k_busy{"terrain streaming", "particle flipbooks"};

TEST(CaptureSettle, NothingPendingCapturesAtOnce) {
    CaptureSettle s(10.0);
    EXPECT_EQ(s.step(k_idle, 5.0), Step::capture);
    EXPECT_EQ(s.held_frames(), 0U);
    EXPECT_DOUBLE_EQ(s.waited_s(), 0.0);
    EXPECT_FALSE(s.timed_out());
    EXPECT_EQ(s.report(), "0.000\t0\t0\t");
}

TEST(CaptureSettle, HoldsWhilePendingThenCaptures) {
    CaptureSettle s(10.0);
    EXPECT_EQ(s.step(k_busy, 100.0), Step::hold);
    EXPECT_EQ(s.step(k_busy, 101.5), Step::hold);
    EXPECT_EQ(s.pending(), "terrain streaming, particle flipbooks");
    EXPECT_EQ(s.step(k_idle, 102.25), Step::capture);
    EXPECT_EQ(s.held_frames(), 2U);
    EXPECT_DOUBLE_EQ(s.waited_s(), 2.25);
    EXPECT_FALSE(s.timed_out());
    // Settled: the report carries no pending work.
    EXPECT_EQ(s.report(), "2.250\t2\t0\t");
}

TEST(CaptureSettle, TimeoutCapturesAnywayAndNamesWhatWasPending) {
    CaptureSettle s(3.0);
    EXPECT_EQ(s.step(k_busy, 0.0), Step::hold);
    EXPECT_EQ(s.step(k_busy, 2.9), Step::hold);
    EXPECT_EQ(s.step(k_busy, 3.0), Step::capture);
    EXPECT_TRUE(s.timed_out());
    EXPECT_EQ(s.held_frames(), 2U);
    EXPECT_EQ(s.report(), "3.000\t2\t1\tterrain streaming, particle flipbooks");
    // Once timed out it never holds again.
    EXPECT_EQ(s.step(k_busy, 4.0), Step::capture);
}

TEST(CaptureSettle, DisabledNeverHolds) {
    CaptureSettle s(0.0);
    EXPECT_FALSE(s.enabled());
    EXPECT_EQ(s.step(k_busy, 0.0), Step::capture);
    EXPECT_EQ(s.held_frames(), 0U);
}

TEST(CaptureSettle, TimeoutFromEnvironment) {
    using quat::app::k_default_settle_timeout_s;
    using quat::app::settle_timeout_from_env;
    EXPECT_DOUBLE_EQ(settle_timeout_from_env(nullptr), k_default_settle_timeout_s);
    EXPECT_DOUBLE_EQ(settle_timeout_from_env("0"), 0.0);
    EXPECT_DOUBLE_EQ(settle_timeout_from_env("45.5"), 45.5);
    EXPECT_DOUBLE_EQ(settle_timeout_from_env("abc"), k_default_settle_timeout_s);
    EXPECT_DOUBLE_EQ(settle_timeout_from_env("-1"), k_default_settle_timeout_s);
    EXPECT_DOUBLE_EQ(settle_timeout_from_env("5000"), k_default_settle_timeout_s);
}

// #419 review: a job that has finished but whose result the main thread has
// not applied yet still counts. The terrain tile is applied after the scene
// is gathered, so the frame it finishes on would show the world without it.
TEST(CaptureSettle, AFinishedJobIsPendingUntilItsResultIsConsumed) {
    using quat::app::pending_until_consumed;
    std::future<int> none;
    EXPECT_FALSE(pending_until_consumed(none));
    std::promise<int> promise;
    std::future<int> job = promise.get_future();
    EXPECT_TRUE(pending_until_consumed(job)); // running
    promise.set_value(7);
    ASSERT_EQ(job.wait_for(std::chrono::seconds(0)), std::future_status::ready);
    EXPECT_TRUE(pending_until_consumed(job)) << "finished, not yet applied";
    EXPECT_EQ(job.get(), 7);
    EXPECT_FALSE(pending_until_consumed(job));
}

TEST(CaptureSettle, ReportIsWrittenNextToTheScreenshot) {
    quat::test::TempDir dir("capture_settle");
    const std::filesystem::path shot = dir.path() / "vista.ppm";
    CaptureSettle s(1.0);
    (void)s.step(k_busy, 0.0);
    (void)s.step(k_busy, 1.0);
    ASSERT_TRUE(quat::app::write_settle_report(shot, s).has_value());
    std::ifstream in(dir.path() / "vista.ppm.settle.tsv");
    ASSERT_TRUE(in.good());
    std::stringstream text;
    text << in.rdbuf();
    EXPECT_EQ(text.str(), "waited_s\theld_frames\ttimed_out\tpending\n"
                          "1.000\t1\t1\tterrain streaming, particle flipbooks\n");
}

} // namespace
