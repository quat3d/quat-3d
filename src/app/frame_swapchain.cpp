// FrameRenderer::ensure_swapchain — the surface / swapchain rebuild between
// frames (issue #234): after a resize, a move to another display or a change
// of its backing scale, an out-of-date acquire / present, or a lost surface.
// The sequence is quat::app::ensure_swapchain (swapchain_rebuild.cpp); this
// file supplies its operations on the present target (the window's swapchain,
// or the offscreen ring of headless present mode, which is rebuilt the same
// way on a resolution change and never loses a surface) and the device.

#include <cstdio>
#include <string>
#include <string_view>

#include "app/frame_renderer.hpp"
#include "app/load_transfer.hpp"
#include "app/swapchain_rebuild.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/formats.hpp"
#include "engine/rhi/present_target.hpp"

namespace quat::app {

class FrameSwapchainOps final : public SwapchainRebuildOps {
public:
    explicit FrameSwapchainOps(FrameRenderer& r) : r_(r) {}

    bool swapchain_ready() const override { return r_.present_target_->ready(); }
    VkExtent2D requested_extent() const override {
        return r_.present_target_->requested_extent();
    }

    bool idle_presentation() override {
        // Every frame that used the old images, then every present of them:
        // the frame fences cover only the queue submits, and a swapchain (or
        // its surface) destroyed with a present in flight is undefined
        // (VUID-vkDestroySwapchainKHR-swapchain-01282), the crash class of
        // #126 / #234 on MoltenVK. The fence waits are bounded, so a GPU that
        // hangs while the window moves takes the device-loss path (#110).
        if (auto idle = r_.fences_.wait_all(); !idle) {
            std::fprintf(stderr, "[fatal] %s\n", describe_gpu_fault(idle.error()).c_str());
            return false;
        }
        if (auto presents = r_.fences_.drain_presents(); !presents) {
            std::fprintf(stderr, "[fatal] %s\n", describe_gpu_fault(presents.error()).c_str());
            return false;
        }
        return true;
    }

    void release_swapchain() override { r_.present_target_->release(); }

    std::expected<VkSurfaceKHR, std::string> recreate_surface() override {
        if (!r_.recreate_surface_) return std::unexpected("no way to recreate the window surface");
        auto surface = r_.recreate_surface_();
        if (!surface) return std::unexpected(surface.error().message);
        return *surface;
    }

    void set_surface(VkSurfaceKHR surface) override {
        if (r_.attach_surface_) r_.attach_surface_(surface);
    }

    std::expected<engine::rhi::SwapchainStatus, std::string>
    rebuild(VkExtent2D window_pixels) override {
        auto rebuilt = r_.present_target_->recreate(window_pixels);
        if (!rebuilt) return std::unexpected(rebuilt.error().message);
        return *rebuilt;
    }

    std::expected<void, std::string> on_rebuilt() override { return r_.after_swapchain_rebuild(); }

    void log(std::string_view line) override {
        std::fprintf(stderr, "%.*s\n", static_cast<int>(line.size()), line.data());
    }

private:
    FrameRenderer& r_;
};

FrameRenderer::SwapchainState FrameRenderer::ensure_swapchain(VkExtent2D pixel_extent) {
    FrameSwapchainOps ops(*this);
    return quat::app::ensure_swapchain(surface_health_, ops, pixel_extent);
}

std::expected<void, std::string> FrameRenderer::after_swapchain_rebuild() {
    recreate_render_finished();
    const VkFormat format = present_target_->format();
    if (format != built_format_) {
        // The swapchain keeps its format whenever the surface still offers
        // it; another surface (another display's) may not. Everything built
        // for the old format is rebuilt; nothing is in flight (the rebuild
        // drained the frames and presents).
        std::fprintf(stderr, "[rhi] swapchain format changed (%d -> %d); rebuilding the passes "
                             "that write it\n",
                     static_cast<int>(built_format_), static_cast<int>(format));
        if (format == VK_FORMAT_UNDEFINED) {
            return std::unexpected("the rebuilt swapchain has no format");
        }
        const VkFormat ldr = engine::rhi::storage_unorm(format);
        for (auto& f : frames_) {
            auto tone = engine::renderer::TonemapPass::create(*device_, *allocator_,
                                                              *pipeline_cache_, shader_dir_, ldr);
            if (!tone) return std::unexpected("tonemap pass: " + tone.error().message);
            f.tonemap = std::move(*tone);
            auto lines = engine::renderer::DebugLinePass::create(
                *device_, *allocator_, *pipeline_cache_, shader_dir_, ldr);
            if (!lines) return std::unexpected("debug line pass: " + lines.error().message);
            f.debug_lines = std::move(*lines);
#ifdef ENGINE_EDITOR
            // The editor viewport's image is in the LDR format: recreated on
            // its next use.
            f.viewport_extent = {0, 0};
#endif
        }
#ifdef ENGINE_EDITOR
        if (editor_active_) {
            std::string error;
            const bool ok = with_load_transfer(
                *device_, [&](const engine::rhi::TransferContext& transfer) {
                    for (auto& f : frames_) {
                        auto ui = engine::renderer::ImGuiPass::create(
                            *device_, *allocator_, *pipeline_cache_, transfer, shader_dir_,
                            format);
                        if (!ui) {
                            error = ui.error().message;
                            return;
                        }
                        f.imgui = std::move(*ui);
                    }
                });
            if (!ok || !error.empty()) {
                return std::unexpected("UI pass: " + (error.empty() ? "upload failed" : error));
            }
        }
#endif
        ldr_format_ = ldr;
        built_format_ = format;
    }
    std::fprintf(stderr, "[app] swapchain recreated: %ux%u px (window %ux%u px)\n",
                 present_target_->extent().width, present_target_->extent().height,
                 present_target_->requested_extent().width,
                 present_target_->requested_extent().height);
    return {};
}

} // namespace quat::app
