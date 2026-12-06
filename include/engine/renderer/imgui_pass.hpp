#pragma once

// ImGuiPass — editor UI overlay (Phase 9, Slice 9.1).
//
// Renders ImGui draw data over the final swapchain image as the last graph
// pass. The engine's descriptor model is VK_EXT_descriptor_buffer, which may
// not be mixed with classic descriptor sets in one command buffer — so this is
// a from-scratch ImGui renderer on the engine RHI (pipeline + descriptor
// buffer + per-frame vertex upload), NOT the stock imgui_impl_vulkan backend
// (which allocates descriptor sets from pools). Only the SDL3 platform backend
// (input/windowing, no Vulkan) is reused, in src/editor.
//
// ImGui types stay out of this header (forward-declared ImDrawData) per the
// project rule: ImGui headers only in src/editor/ and src/renderer/imgui_*.cpp.
//
// Colour space (issue #92): ImGui's colours and its font antialiasing are
// authored for blending in gamma (sRGB-encoded) space. The pass therefore
// passes vertex colours through unmodified and blends on the target's stored
// bytes — never in linear space, which washes dark-on-light text out to grey:
//   * a UNORM target is drawn directly;
//   * an sRGB target with a UNORM view (RenderGraph::set_unorm_view; the
//     mutable-format swapchain, VK_KHR_swapchain_mutable_format) is drawn
//     through that view;
//   * any other sRGB target gets the UI drawn through the UNORM view of a
//     scratch image stored in the target's format, whose bytes are then
//     copied over it (overlay mode first copies the target's bytes in) —
//     bit-identical to the view path, one or two same-format copies dearer
//     (rhi::add_byte_copy: no UNORM <-> sRGB copies into a swapchain).
// Textures are sampled the same way, without sRGB decode: ImGui's textures
// (the font atlas, pages the application creates) are UNORM, and the viewport image must be UNORM or carry a UNORM view, so the
// tonemapped scene's encoded bytes reach the screen exactly as in the game
// view.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/imgui_textures.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"

struct ImDrawData;

namespace engine::rhi {
class Device;
class PipelineCache;
}

namespace engine::renderer {

class ImGuiPass {
public:
    // ImTextureID values understood by this renderer. The viewport id is what
    // the editor's Viewport panel passes to ImGui::Image: it resolves to the
    // offscreen scene image handed to add_to_graph. Every other id comes from
    // ImGuiTextures (the font atlas and the textures ImGui owns, E8.4c).
    static constexpr std::uint64_t viewport_texture_id = 2;

    // Builds the UI pipeline for targets of `output_format` (an sRGB format
    // or its UNORM twin; the pipeline renders the UNORM one) and tells the
    // ImGui context of the CURRENT thread that this renderer follows texture
    // requests (ImGuiBackendFlags_RendererHasTextures): the font atlas is
    // uploaded, grown and recreated by add_to_graph as ImGui asks. One ImGui
    // context must exist before this call.
    //
    // The frame-in-flight slots of one renderer share one ImGuiTextures (a
    // texture's request is made once, whichever frame sees it): the first
    // pass creates it (textures()), the others pass it back as `textures`.
    [[nodiscard]] static std::expected<ImGuiPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, VkFormat output_format,
           std::shared_ptr<ImGuiTextures> textures = nullptr);

    ImGuiPass() = default;
    ImGuiPass(ImGuiPass&&) noexcept = default;
    ImGuiPass& operator=(ImGuiPass&&) noexcept = default;
    ImGuiPass(const ImGuiPass&) = delete;
    ImGuiPass& operator=(const ImGuiPass&) = delete;

    // The texture cache this pass draws with, to share with the other
    // frame-in-flight slots (create's `textures`).
    [[nodiscard]] const std::shared_ptr<ImGuiTextures>& textures() const { return textures_; }

    // Copies `draw_data` (vertices, indices, clipped draw commands) into this
    // pass's host-visible buffers and appends a graphics pass compositing the
    // UI over `target`. No-op when there is nothing to draw. The copy means
    // `draw_data` only needs to stay valid for this call, and each
    // frame-in-flight slot owns its own ImGuiPass instance.
    //
    // `viewport`, when valid, is the offscreen scene image the Viewport panel
    // samples (ImGui::Image with viewport_texture_id); the pass declares the
    // read so the graph orders/transitions it. It is sampled through its
    // UNORM view (stored bytes); an sRGB viewport without one is an error.
    // `clear` clears `target` first (editor mode owns the whole swapchain)
    // instead of compositing (LOAD). `target` must be of the create() format
    // family; see the header comment for how an sRGB target is reached.
    [[nodiscard]] std::expected<void, core::Error>
    add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle target, VkExtent2D extent,
                 const ImDrawData* draw_data, rhi::ResourceHandle viewport = {},
                 bool clear = false);

private:
    struct UiDrawCmd {
        VkRect2D      scissor{};
        std::uint32_t index_count = 0;
        std::uint32_t first_index = 0;
        std::int32_t  vertex_offset = 0;
        std::uint64_t texture = 0; // ImTextureID of the draw command
    };

    [[nodiscard]] std::expected<void, core::Error> ensure_buffers(VkDeviceSize vertex_bytes,
                                                                  VkDeviceSize index_bytes);

    const rhi::Device* device_    = nullptr; // non-owning
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning

    VkFormat             pipeline_format_ = VK_FORMAT_UNDEFINED; // UNORM
    rhi::ManagedPipeline pipeline_;

    // The descriptor layout, sampler and the GPU copies of ImGui's textures:
    // shared by the frame-in-flight slots.
    std::shared_ptr<ImGuiTextures> textures_;
    // The Viewport panel's scene image (rewritten every frame: the resolved
    // view changes when the panel is resized). Created lazily on first use,
    // after this pass has stopped moving.
    rhi::DescriptorBuffer viewport_descriptor_;
    bool                  viewport_descriptor_ready_ = false;

    // Host-visible, persistently mapped; grown on demand, rewritten per frame.
    rhi::GpuBuffer vertex_buffer_;
    rhi::GpuBuffer index_buffer_;

    // Per-frame state captured by add_to_graph for the execute lambda.
    std::vector<UiDrawCmd> frame_cmds_;
    float                  frame_scale_[2]{1.0F, 1.0F};
    float                  frame_translate_[2]{-1.0F, -1.0F};
};

} // namespace engine::renderer
