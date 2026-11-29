// Issue #234: FrameRenderer::ensure_swapchain's sequence
// (app/swapchain_rebuild.hpp) end to end over fake operations: the order of
// the waits, the surface release and recreation and the rebuild, and every
// error branch. The GPU side (a real swapchain with frames presented across
// rebuilds) is tests/rhi/swapchain_rebuild_test.cpp.

#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "app/surface_health.hpp"
#include "app/swapchain_rebuild.hpp"

namespace {

using engine::rhi::SwapchainStatus;
using quat::app::SurfaceHealth;
using quat::app::SwapchainState;

class FakeRebuildOps final : public quat::app::SwapchainRebuildOps {
public:
    // Inputs.
    bool                         ready = true;
    VkExtent2D                   requested{1280, 800};
    bool                         idle_ok = true;
    std::vector<SwapchainStatus> rebuild_results; // consumed front first; empty: ready
    bool                         rebuild_error = false;
    bool                         surface_error = false;
    bool                         on_rebuilt_ok = true;
    // What happened.
    std::vector<std::string> calls;
    std::vector<std::string> logs;

    bool swapchain_ready() const override { return ready; }
    VkExtent2D requested_extent() const override { return requested; }
    bool idle_presentation() override {
        calls.emplace_back("idle");
        return idle_ok;
    }
    void release_swapchain() override {
        calls.emplace_back("release");
        ready = false;
    }
    std::expected<VkSurfaceKHR, std::string> recreate_surface() override {
        calls.emplace_back("recreate_surface");
        if (surface_error) return std::unexpected("no surface for the window");
        return VkSurfaceKHR{};
    }
    void set_surface(VkSurfaceKHR) override { calls.emplace_back("set_surface"); }
    std::expected<SwapchainStatus, std::string> rebuild(VkExtent2D window) override {
        calls.emplace_back("rebuild");
        if (rebuild_error) return std::unexpected("vkCreateSwapchainKHR failed (-3)");
        requested = window;
        SwapchainStatus status = SwapchainStatus::ready;
        if (!rebuild_results.empty()) {
            status = rebuild_results.front();
            rebuild_results.erase(rebuild_results.begin());
        }
        ready = status == SwapchainStatus::ready;
        return status;
    }
    std::expected<void, std::string> on_rebuilt() override {
        calls.emplace_back("on_rebuilt");
        if (!on_rebuilt_ok) return std::unexpected("UI pass: upload failed");
        return {};
    }
    void log(std::string_view line) override { logs.emplace_back(line); }

    [[nodiscard]] bool logged(std::string_view text) const {
        for (const std::string& l : logs) {
            if (l.find(text) != std::string::npos) return true;
        }
        return false;
    }
};

using Calls = std::vector<std::string>;

TEST(SwapchainRebuild, NothingDueTouchesNothing) {
    SurfaceHealth health;
    FakeRebuildOps ops;
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::ready);
    EXPECT_TRUE(ops.calls.empty());
}

TEST(SwapchainRebuild, AResizeWaitsFramesAndPresentsThenRebuilds) {
    SurfaceHealth health;
    FakeRebuildOps ops;
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {2560, 1600}), SwapchainState::ready);
    EXPECT_EQ(ops.calls, (Calls{"idle", "rebuild", "on_rebuilt"}));
    EXPECT_EQ(ops.requested.width, 2560U);
    ops.calls.clear();
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {2560, 1600}), SwapchainState::ready);
    EXPECT_TRUE(ops.calls.empty()) << "rebuilt once";
}

TEST(SwapchainRebuild, AGpuFaultWhileWaitingStopsBeforeAnythingIsDestroyed) {
    SurfaceHealth health;
    health.request_surface();
    FakeRebuildOps ops;
    ops.idle_ok = false;
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::failed);
    EXPECT_EQ(ops.calls, (Calls{"idle"}));
}

TEST(SwapchainRebuild, ALostSurfaceIsReleasedBeforeItIsReplaced) {
    SurfaceHealth health;
    health.request_surface();
    FakeRebuildOps ops;
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::ready);
    EXPECT_EQ(ops.calls, (Calls{"idle", "release", "recreate_surface", "set_surface", "rebuild",
                                "on_rebuilt"}));
    EXPECT_TRUE(ops.logged("[rhi] window surface recreated (attempt 1)"));
}

TEST(SwapchainRebuild, AFailedSurfaceRecreateIsFatalAfterTheRelease) {
    SurfaceHealth health;
    health.request_surface();
    FakeRebuildOps ops;
    ops.surface_error = true;
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::failed);
    EXPECT_EQ(ops.calls, (Calls{"idle", "release", "recreate_surface"}));
    EXPECT_TRUE(ops.logged("[fatal] surface recreate failed: no surface for the window"));
}

TEST(SwapchainRebuild, ASurfaceLostDuringTheRebuildPausesAndRecreatesItNextFrame) {
    SurfaceHealth health;
    health.request_swapchain();
    FakeRebuildOps ops;
    ops.rebuild_results = {SwapchainStatus::surface_lost};
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::paused);
    EXPECT_EQ(ops.calls, (Calls{"idle", "rebuild"}));
    ops.calls.clear();
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::ready);
    EXPECT_EQ(ops.calls, (Calls{"idle", "release", "recreate_surface", "set_surface", "rebuild",
                                "on_rebuilt"}));
}

// A new surface lost again at once (Device::recreate_surface hands it back;
// the build reports surface_lost) counts against the bound, then gives up.
TEST(SwapchainRebuild, ASurfaceLostOverAndOverGivesUpAfterTheBound) {
    SurfaceHealth health;
    health.request_surface();
    FakeRebuildOps ops;
    ops.rebuild_results.assign(16, SwapchainStatus::surface_lost);
    for (std::uint32_t i = 0; i < SurfaceHealth::k_max_surface_rebuilds; ++i) {
        EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::paused)
            << i;
    }
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::failed);
    EXPECT_TRUE(ops.logged("lost 4 times in a row"));
}

TEST(SwapchainRebuild, AZeroExtentPausesLogsOnceAndResumes) {
    SurfaceHealth health;
    health.request_swapchain();
    FakeRebuildOps ops;
    ops.rebuild_results = {SwapchainStatus::zero_extent, SwapchainStatus::zero_extent};
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::paused);
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::paused);
    int pause_lines = 0;
    for (const std::string& l : ops.logs) pause_lines += l.find("presentation paused") != std::string::npos;
    EXPECT_EQ(pause_lines, 1);
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::ready);
    EXPECT_FALSE(health.paused());
    EXPECT_EQ(ops.calls.back(), "on_rebuilt");
}

TEST(SwapchainRebuild, ASwapchainThatDoesNotExistIsBuilt) {
    SurfaceHealth health;
    FakeRebuildOps ops;
    ops.ready = false; // created against a 0x0 surface at startup
    EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::ready);
    EXPECT_EQ(ops.calls, (Calls{"idle", "rebuild", "on_rebuilt"}));
}

TEST(SwapchainRebuild, RebuildAndFollowUpErrorsAreFatal) {
    {
        SurfaceHealth health;
        health.request_swapchain();
        FakeRebuildOps ops;
        ops.rebuild_error = true;
        EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::failed);
        EXPECT_TRUE(ops.logged("[fatal] swapchain recreate failed: vkCreateSwapchainKHR failed"));
    }
    {
        // A format change whose passes cannot be rebuilt.
        SurfaceHealth health;
        health.request_swapchain();
        FakeRebuildOps ops;
        ops.on_rebuilt_ok = false;
        EXPECT_EQ(quat::app::ensure_swapchain(health, ops, {1280, 800}), SwapchainState::failed);
        EXPECT_TRUE(ops.logged("[fatal] UI pass: upload failed"));
    }
}

} // namespace
