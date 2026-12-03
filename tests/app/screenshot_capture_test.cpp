// ScreenshotCapture's frame assignment (#510, from the #492 review): a
// request with its own camera or debug overlays is taken from a frame drawn
// for it alone; viewport requests wait for a frame that used the viewport
// camera. record() is driven with an undefined colour format, which takes
// the requests the frame was rendered for and fails them before any Vulkan
// call (the allocator only has to exist, hence the GPU fixture);
// pending_count() shows who was taken.

#include <optional>

#include <gtest/gtest.h>

#include "app/screenshot_capture.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace remote = engine::remote;
namespace s = engine::scene;

remote::ScreenshotRequest viewport_shot() { return {}; }

remote::ScreenshotRequest overlay_shot(bool colliders) {
    remote::ScreenshotRequest r;
    s::DebugOverlays o;
    o.colliders = colliders;
    r.overlays = o;
    return r;
}

// One frame: begin_frame, then record() against an unusable source.
void run_frame(quat::app::ScreenshotCapture& capture, engine::rhi::GpuAllocator& allocator) {
    (void)capture.begin_frame();
    capture.record(VK_NULL_HANDLE, 0, quat::app::CaptureSource{}, allocator);
}

TEST(ScreenshotCapture, AnOverlaysOnlyRequestGetsTheFrameThatDrewItsOverlays) {
    quat::app::ScreenshotCapture capture(2);
    capture.request(overlay_shot(true), remote::Responder{});

    // No camera of its own, so the frame keeps the viewport camera...
    EXPECT_FALSE(capture.begin_frame().has_value());
    // ...but draws the request's overlays, not the toggles.
    ASSERT_TRUE(capture.frame_overlays().has_value());
    EXPECT_TRUE(capture.frame_overlays()->colliders);
}

TEST(GpuScreenshotCapture, ViewportShotsWaitForTheNextFrameWhenAnOverlayShotOwnsThisOne) {
    quat::app::ScreenshotCapture capture(2);
    capture.request(viewport_shot(), remote::Responder{});
    capture.request(overlay_shot(true), remote::Responder{});
    capture.request(viewport_shot(), remote::Responder{});
    ASSERT_EQ(capture.pending_count(), 3U);
    QUAT_REQUIRE_GPU(ctx);

    // Frame 1 is the overlay shot's: only it is taken.
    run_frame(capture, ctx->allocator);
    EXPECT_EQ(capture.pending_count(), 2U);

    // Frame 2 has no own-frame request left: both viewport shots go together.
    (void)capture.begin_frame();
    EXPECT_FALSE(capture.frame_overlays().has_value());
    capture.record(VK_NULL_HANDLE, 0, quat::app::CaptureSource{}, ctx->allocator);
    EXPECT_EQ(capture.pending_count(), 0U);
}

TEST(ScreenshotCapture, AnEmptyOverlayListIsStillItsOwnFrame) {
    quat::app::ScreenshotCapture capture(2);
    capture.request(overlay_shot(false), remote::Responder{});
    capture.request(viewport_shot(), remote::Responder{});
    (void)capture.begin_frame();
    ASSERT_TRUE(capture.frame_overlays().has_value());
    EXPECT_FALSE(capture.frame_overlays()->any());
}

} // namespace
