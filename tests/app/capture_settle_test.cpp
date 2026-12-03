// Capture settling (capture_settle.hpp, #408 / #409 / #215): a bounded
// capture holds its captured frame while asynchronous work is pending, up
// to a wall-clock limit, and reports the wait next to the screenshot.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <sstream>
#include <string>
#include <string_view>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include "app/capture_settle.hpp"
#include "engine/physics/physics_world.hpp"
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

// ---------------------------------------------------------------------------
// #529 / #533: a capture is a function of frames, not of the wall clock.
// ---------------------------------------------------------------------------

namespace {

using quat::app::capture_frame_dt;
using quat::app::capture_render_index;
using quat::app::k_capture_converge_frames;

// What the shot inherits: the frame index it renders with and the number of
// frames its temporal history holds (since the run began, or since the reset
// the converge phase made).
struct ShotState {
    std::uint64_t render_index = 0;
    std::uint64_t history_frames = 0;
    bool          reset = false;
    bool          operator==(const ShotState&) const = default;
};

// Application::run_frame's capture logic over a fake world whose asynchronous
// work lands on loop iteration `lands_at` (wall-clock dependent: a slower
// runner lands later).
ShotState simulate_capture(std::uint64_t max_frames, std::uint64_t lands_at) {
    CaptureSettle settle(1000.0, k_capture_converge_frames);
    std::uint64_t presented = 0;
    std::uint64_t rendered = 0;
    std::uint64_t loop = 0; // every loop iteration, held or not
    std::uint64_t history = 0;
    bool          reset = false;
    for (;;) {
        const bool pending = loop <= lands_at;
        const std::array<std::string_view, 1> work{"terrain tile"};
        const std::span<const std::string_view> p =
            pending ? std::span<const std::string_view>(work) : std::span<const std::string_view>{};
        settle.observe(p);
        const bool capture_frame = presented + 1 >= max_frames;
        const Step step = capture_frame ? settle.step(p, static_cast<double>(loop)) : Step::capture;
        const bool converging = step == Step::converge;
        const bool frozen = step != Step::capture;
        if (converging && settle.restarts_history()) {
            reset = true;
            history = 0;
        }
        const std::uint64_t index =
            capture_render_index(settle.converged_frames(), converging, presented, rendered);
        ++history; // this frame joins the history
        if (capture_frame && !frozen) return {index, history, reset};
        ++rendered;
        ++loop;
        if (!frozen) ++presented;
    }
}

// The capture of a world whose asynchronous work lands late (during or after
// the frame budget, however long the runner takes) is the same shot: same
// frame index, same history length from the same reset.
TEST(CaptureDeterminism, LateAsyncArrivalDoesNotChangeTheShot) {
    constexpr std::uint64_t k_frames = 60;
    const ShotState reference = simulate_capture(k_frames, k_frames - 5);
    for (const std::uint64_t lands_at :
         {k_frames - 20, k_frames - 5, k_frames + 3, k_frames + 40, k_frames + 500}) {
        const ShotState got = simulate_capture(k_frames, lands_at);
        EXPECT_EQ(got, reference) << "work landing on frame " << lands_at;
    }
    EXPECT_TRUE(reference.reset);
    EXPECT_EQ(reference.history_frames, k_capture_converge_frames + 1U);
}

// Work that landed long before the shot leaves the run as it was: no reset,
// the frame index of an unheld run.
TEST(CaptureDeterminism, EarlyArrivalKeepsTheUnheldRun) {
    constexpr std::uint64_t k_frames = 200;
    const ShotState a = simulate_capture(k_frames, 3);
    const ShotState b = simulate_capture(k_frames, 20);
    EXPECT_EQ(a, b);
    EXPECT_FALSE(a.reset);
    EXPECT_EQ(a.render_index, k_frames - 1);
}

// Holds and converge frames feed the simulation nothing; a fixed dt run never
// reads the measured frame time, however it jitters.
TEST(CaptureDeterminism, FixedDtIgnoresMeasuredFrameTime) {
    constexpr float k_fixed = 0.0666667F;
    std::uint32_t   rng = 12345U;
    for (int i = 0; i < 200; ++i) {
        rng = rng * 1664525U + 1013904223U;
        const float jitter = 0.0005F + static_cast<float>(rng >> 8U) * (0.5F / 16777216.0F);
        EXPECT_EQ(capture_frame_dt(k_fixed, jitter, false), k_fixed);
        EXPECT_EQ(capture_frame_dt(k_fixed, jitter, true), 0.0F);
    }
    // Without a fixed dt (normal play) the measured time is used, unchanged.
    EXPECT_EQ(capture_frame_dt(std::nullopt, 0.02F, false), 0.02F);
    EXPECT_EQ(capture_frame_dt(std::nullopt, 0.02F, true), 0.0F);
}

// Physics fed through the capture dt policy ends in the same pose however the
// real frames jitter (the fixed 1/120 s accumulator sees the same dt).
std::vector<glm::vec3> run_physics_capture(std::uint32_t seed) {
    using engine::physics::Layer;
    using engine::physics::Motion;
    using engine::physics::PhysicsWorld;
    auto w = PhysicsWorld::create();
    EXPECT_TRUE(w.has_value());
    if (!w) return {};
    PhysicsWorld             world = std::move(*w);
    PhysicsWorld::BodyParams floor;
    floor.shape = world.create_box(glm::vec3(50.0F, 1.0F, 50.0F));
    floor.position = glm::vec3(0.0F, -1.0F, 0.0F);
    floor.motion = Motion::static_body;
    floor.layer = Layer::static_body;
    EXPECT_NE(world.add_body(floor), PhysicsWorld::invalid_body);
    std::vector<std::uint32_t> bodies;
    for (int i = 0; i < 5; ++i) {
        PhysicsWorld::BodyParams b;
        b.shape = i % 2 == 0 ? world.create_box(glm::vec3(0.5F)) : world.create_sphere(0.5F);
        b.position =
            glm::vec3(0.3F * static_cast<float>(i), 2.0F + 1.2F * static_cast<float>(i), 0.1F);
        b.motion = Motion::dynamic;
        b.mass = 0.0F;
        bodies.push_back(world.add_body(b));
    }
    std::uint32_t rng = seed;
    for (int frame = 0; frame < 90; ++frame) {
        rng = rng * 1664525U + 1013904223U;
        const float measured = 0.001F + static_cast<float>(rng >> 8U) * (0.4F / 16777216.0F);
        world.update(capture_frame_dt(0.0666667F, measured, false));
    }
    std::vector<glm::vec3> out;
    for (const std::uint32_t body : bodies) {
        glm::vec3 p(0.0F);
        glm::quat q(1.0F, 0.0F, 0.0F, 0.0F);
        world.body_transform(body, p, q);
        out.push_back(p);
    }
    return out;
}

TEST(CaptureDeterminism, PhysicsPoseIsIndependentOfRealFrameTimes) {
    const std::vector<glm::vec3> a = run_physics_capture(1U);
    const std::vector<glm::vec3> b = run_physics_capture(987654321U);
    ASSERT_EQ(a.size(), b.size());
    ASSERT_FALSE(a.empty());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].x, b[i].x) << "body " << i;
        EXPECT_EQ(a[i].y, b[i].y) << "body " << i;
        EXPECT_EQ(a[i].z, b[i].z) << "body " << i;
    }
}

// The converge phase itself: it follows a hold, counts frames, restarts the
// history once, and a new hold starts it over.
TEST(CaptureDeterminism, ConvergeFollowsAHoldAndCountsFrames) {
    CaptureSettle s(10.0, 3);
    EXPECT_EQ(s.step(k_busy, 0.0), Step::hold);
    EXPECT_EQ(s.step(k_idle, 1.0), Step::converge);
    EXPECT_TRUE(s.restarts_history());
    EXPECT_EQ(s.converged_frames(), 1U);
    EXPECT_EQ(s.step(k_idle, 2.0), Step::converge);
    EXPECT_FALSE(s.restarts_history());
    EXPECT_EQ(s.step(k_busy, 3.0), Step::hold); // new work: start over
    EXPECT_EQ(s.converged_frames(), 0U);
    EXPECT_EQ(s.step(k_idle, 4.0), Step::converge);
    EXPECT_EQ(s.step(k_idle, 5.0), Step::converge);
    EXPECT_EQ(s.step(k_idle, 6.0), Step::converge);
    EXPECT_EQ(s.step(k_idle, 7.0), Step::capture);
}

} // namespace
