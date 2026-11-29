// Issue #234: moving the editor window to another display (a DisplayLink
// screen on macOS) must rebuild the surface / swapchain instead of crashing.
// The decisions are window-free (app/surface_health.hpp): present results map
// to verdicts, window events to rebuild requests with one log line per display
// or scale change, and SurfaceHealth sequences the rebuilds, pausing on a 0x0
// surface. The replay test drives the same sequence the frame loop sees when
// the window is dragged from a Retina panel to a DisplayLink display.

#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "app/surface_health.hpp"

namespace {

using quat::app::classify_present_result;
using quat::app::DisplayWatch;
using quat::app::PresentVerdict;
using quat::app::SurfaceEventKind;
using quat::app::SurfaceHealth;
using quat::app::WindowDisplay;
using Step = SurfaceHealth::Step;

[[nodiscard]] WindowDisplay display(std::uint32_t id, const char* name, float scale,
                                    VkExtent2D pixels) {
    return WindowDisplay{.display_id = id,
                         .display_name = name,
                         .pixel_density = scale,
                         .display_scale = scale,
                         .pixels = pixels};
}

TEST(SurfaceHealth, PresentResultsMapToVerdicts) {
    EXPECT_EQ(classify_present_result(VK_SUCCESS), PresentVerdict::ok);
    EXPECT_EQ(classify_present_result(VK_SUBOPTIMAL_KHR), PresentVerdict::rebuild_swapchain);
    EXPECT_EQ(classify_present_result(VK_ERROR_OUT_OF_DATE_KHR),
              PresentVerdict::rebuild_swapchain);
    EXPECT_EQ(classify_present_result(VK_ERROR_SURFACE_LOST_KHR), PresentVerdict::rebuild_surface);
    // Device loss stays on the fault path (#123).
    EXPECT_EQ(classify_present_result(VK_ERROR_DEVICE_LOST), PresentVerdict::fault);
    EXPECT_EQ(classify_present_result(VK_ERROR_OUT_OF_DEVICE_MEMORY), PresentVerdict::fault);
}

TEST(SurfaceHealth, NothingIsDueForAFreshMatchingSwapchain) {
    const SurfaceHealth health;
    EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::none);
    // A size or density change without an event is still noticed.
    EXPECT_EQ(health.pending({2560, 1600}, {1280, 800}), Step::rebuild_swapchain);
}

TEST(SurfaceHealth, ZeroExtentPausesUntilTheSurfaceHasAnArea) {
    SurfaceHealth health;
    health.request_swapchain();
    EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::rebuild_swapchain);
    health.swapchain_rebuilt(/*zero_extent=*/true);
    EXPECT_TRUE(health.paused());
    // Paused: the surface is re-queried every frame.
    EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::rebuild_swapchain);
    health.swapchain_rebuilt(/*zero_extent=*/false);
    EXPECT_FALSE(health.paused());
    EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::none);
}

TEST(SurfaceHealth, SurfaceLossRebuildsTheSurfaceThenTheSwapchain) {
    SurfaceHealth health;
    health.request_swapchain();
    health.request_surface();
    EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::rebuild_surface);
    EXPECT_TRUE(health.surface_rebuilt());
    EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::rebuild_swapchain);
    health.swapchain_rebuilt(false);
    EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::none);
}

TEST(SurfaceHealth, RepeatedSurfaceLossWithoutAPresentGivesUp) {
    SurfaceHealth health;
    for (std::uint32_t i = 0; i < SurfaceHealth::k_max_surface_rebuilds; ++i) {
        health.request_surface();
        EXPECT_TRUE(health.surface_rebuilt()) << i;
        health.swapchain_rebuilt(false);
    }
    health.request_surface();
    EXPECT_FALSE(health.surface_rebuilt());

    // A presented frame in between resets the count.
    SurfaceHealth recovering;
    for (std::uint32_t i = 0; i < 2 * SurfaceHealth::k_max_surface_rebuilds; ++i) {
        recovering.request_surface();
        EXPECT_TRUE(recovering.surface_rebuilt()) << i;
        recovering.swapchain_rebuilt(false);
        recovering.presented();
    }
}

// A slow drag across two screens on MoltenVK can alternate lost surface,
// rebuild, suboptimal presents, lost surface. Suboptimal frames did reach the
// screen, so they reset the count of losses without a frame presented.
TEST(SurfaceHealth, SuboptimalPresentsCountAsPresentedFrames) {
    SurfaceHealth health;
    for (std::uint32_t i = 0; i < 3 * SurfaceHealth::k_max_surface_rebuilds; ++i) {
        EXPECT_EQ(health.after_present(VK_ERROR_SURFACE_LOST_KHR), PresentVerdict::rebuild_surface);
        EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::rebuild_surface);
        ASSERT_TRUE(health.surface_rebuilt()) << i;
        health.swapchain_rebuilt(false);
        EXPECT_EQ(health.after_present(VK_SUBOPTIMAL_KHR), PresentVerdict::rebuild_swapchain);
        EXPECT_EQ(health.consecutive_surface_rebuilds(), 0U);
        EXPECT_EQ(health.pending({1280, 800}, {1280, 800}), Step::rebuild_swapchain);
        health.swapchain_rebuilt(false);
    }
}

TEST(SurfaceHealth, AfterPresentBooksEachResult) {
    SurfaceHealth health;
    EXPECT_EQ(health.after_present(VK_SUCCESS), PresentVerdict::ok);
    EXPECT_EQ(health.pending({1, 1}, {1, 1}), Step::none);
    EXPECT_EQ(health.after_present(VK_ERROR_OUT_OF_DATE_KHR), PresentVerdict::rebuild_swapchain);
    EXPECT_EQ(health.pending({1, 1}, {1, 1}), Step::rebuild_swapchain);
    health.swapchain_rebuilt(false);
    EXPECT_EQ(health.after_present(VK_ERROR_DEVICE_LOST), PresentVerdict::fault);
    EXPECT_EQ(health.pending({1, 1}, {1, 1}), Step::none) << "device loss is not a rebuild";
}

TEST(DisplayWatch, DisplayAndScaleChangesLogOnceAndRebuild) {
    DisplayWatch watch;
    watch.reset(display(1, "Built-in Retina Display", 2.0F, {2560, 1600}));

    // A resize on the same display rebuilds without a display log line.
    auto resized = watch.on_event(SurfaceEventKind::pixel_size_changed,
                                  display(1, "Built-in Retina Display", 2.0F, {2400, 1600}));
    EXPECT_TRUE(resized.rebuild_swapchain);
    EXPECT_FALSE(resized.log_line.has_value());

    // Moving to a 1x DisplayLink screen: the display line names it and the scale.
    auto moved = watch.on_event(SurfaceEventKind::display_changed,
                                display(3, "DisplayLink DL-6950", 1.0F, {1200, 800}));
    EXPECT_TRUE(moved.rebuild_swapchain);
    ASSERT_TRUE(moved.log_line.has_value());
    EXPECT_EQ(moved.log_line->rfind("[rhi] ", 0), 0U) << *moved.log_line;
    EXPECT_NE(moved.log_line->find("DisplayLink DL-6950"), std::string::npos);
    EXPECT_NE(moved.log_line->find("display 3"), std::string::npos);
    EXPECT_NE(moved.log_line->find("pixel density 1.00"), std::string::npos);

    // The scale event SDL sends right after reports nothing new: no second line,
    // but the surface is still re-queried.
    auto scaled = watch.on_event(SurfaceEventKind::display_scale_changed,
                                 display(3, "DisplayLink DL-6950", 1.0F, {1200, 800}));
    EXPECT_TRUE(scaled.rebuild_swapchain);
    EXPECT_FALSE(scaled.log_line.has_value());

    // A scale change on the same display (the user picked another resolution).
    auto rescaled = watch.on_event(SurfaceEventKind::display_scale_changed,
                                   display(3, "DisplayLink DL-6950", 1.5F, {1800, 1200}));
    EXPECT_TRUE(rescaled.rebuild_swapchain);
    ASSERT_TRUE(rescaled.log_line.has_value());
    EXPECT_NE(rescaled.log_line->find("display scale 1.50"), std::string::npos);
}

// The frame loop's view of dragging the window from a Retina panel to a
// DisplayLink display: display change -> rebuild at the new pixel size; the
// surface is 0x0 for a while (paused); then MoltenVK loses the surface on
// acquire (surface rebuilt, then swapchain); then a scale change; then frames
// present normally. Each step the loop takes is the one SurfaceHealth says.
TEST(DisplayWatch, ReplayedDisplayMoveTakesTheRebuildPath) {
    DisplayWatch watch;
    SurfaceHealth health;
    VkExtent2D built_for{2560, 1600}; // the swapchain's requested_extent()
    watch.reset(display(1, "Built-in Retina Display", 2.0F, built_for));
    int log_lines = 0;

    // One frame of the loop: what the step was, then the rebuild's outcome.
    const auto frame = [&](VkExtent2D window, bool surface_zero) {
        const Step step = health.pending(built_for, window);
        if (step == Step::rebuild_surface) {
            EXPECT_TRUE(health.surface_rebuilt());
        }
        if (step != Step::none) {
            built_for = window;
            health.swapchain_rebuilt(surface_zero);
        }
        return step;
    };
    const auto event = [&](SurfaceEventKind kind, const WindowDisplay& now) {
        const DisplayWatch::Outcome out = watch.on_event(kind, now);
        if (out.log_line) ++log_lines;
        if (out.rebuild_swapchain) health.request_swapchain();
    };

    EXPECT_EQ(frame({2560, 1600}, false), Step::none);

    const WindowDisplay external = display(3, "DisplayLink DL-6950", 1.0F, {1280, 800});
    event(SurfaceEventKind::display_changed, external);
    EXPECT_EQ(frame(external.pixels, /*surface_zero=*/true), Step::rebuild_swapchain);
    EXPECT_TRUE(health.paused());
    EXPECT_EQ(frame(external.pixels, /*surface_zero=*/false), Step::rebuild_swapchain);
    EXPECT_FALSE(health.paused());
    EXPECT_EQ(frame(external.pixels, false), Step::none);

    // MoltenVK reports the surface lost on the next acquire.
    health.request_surface();
    EXPECT_EQ(frame(external.pixels, false), Step::rebuild_surface);
    EXPECT_EQ(health.pending(built_for, external.pixels), Step::none);
    health.presented();

    event(SurfaceEventKind::display_scale_changed,
          display(3, "DisplayLink DL-6950", 2.0F, {2560, 1600}));
    EXPECT_EQ(frame({2560, 1600}, false), Step::rebuild_swapchain);
    EXPECT_EQ(frame({2560, 1600}, false), Step::none);

    EXPECT_EQ(log_lines, 2); // the move, the scale change
    EXPECT_EQ(health.consecutive_surface_rebuilds(), 0U);
}

} // namespace
