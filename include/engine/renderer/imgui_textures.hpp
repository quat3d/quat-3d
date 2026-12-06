#pragma once

// The GPU side of Dear ImGui 1.92's dynamic textures
// (ImGuiBackendFlags_RendererHasTextures; ROADMAP E8.4c). The font atlas
// grows as glyphs are first used and is recreated when the font set or the
// display scale changes, and textures the application creates itself
// (thumbnails, E6) use the same create / update / destroy requests, so the
// renderer owns one GPU image per ImTextureData and follows its Status.
//
// One ImGuiTextures is shared by every frame-in-flight ImGuiPass: ImGui hands
// each request out once, and a single image per texture is safe across
// frames because uploads are recorded into the frame's command buffer in
// queue order, behind a barrier on the previous frame's reads. Staging
// buffers and destroyed textures are released through a DeferredReleaseQueue
// once no frame in flight can still use them.
//
// Private to the renderer's ImGui pass: this header never includes ImGui
// (the project rule keeps ImGui headers in imgui_pass.cpp, imgui_textures.cpp
// and src/editor/).

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/deferred_release_queue.hpp"
#include "engine/core/error.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"

struct ImDrawData;
struct ImTextureData;

namespace engine::rhi {
class Device;
}

namespace engine::renderer {

class ImGuiTextures {
public:
    // The first ImTextureID handed to ImGui for a texture it owns. Lower ids
    // are the engine's own (ImGuiPass::viewport_texture_id).
    static constexpr std::uint64_t first_texture_id = 16;

    // A buffer -> image copy for the frame's command buffer. Plain handles:
    // the staging buffer is kept alive by the cache until the frame is done.
    struct Upload {
        VkBuffer     staging = VK_NULL_HANDLE;
        VkImage      image = VK_NULL_HANDLE;
        VkOffset2D   offset{};
        VkExtent2D   extent{};
        bool         first_use = false; // the image is UNDEFINED before this copy
    };

    // `layout`, `fns` and `sampler` are what the pass's pipeline and
    // descriptor sets are built from (set 0: the texture, then the sampler,
    // at the reflected binding indices `slots`).
    [[nodiscard]] static std::expected<std::shared_ptr<ImGuiTextures>, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator,
           const rhi::DescriptorBufferFunctions& fns, rhi::DescriptorSetLayout layout,
           std::array<std::uint32_t, 2> slots, rhi::Sampler sampler);

    ~ImGuiTextures();
    ImGuiTextures(const ImGuiTextures&) = delete;
    ImGuiTextures& operator=(const ImGuiTextures&) = delete;

    // Follows the Status of every ImTextureData of `draw_data` (create,
    // update, destroy), queuing the GPU copies for take_uploads(). Call once
    // per frame before reading the draw commands' texture ids: a created
    // texture gets its id here.
    [[nodiscard]] std::expected<void, core::Error> sync(const ImDrawData* draw_data);

    // Marks one more frame whose command buffer is being recorded: staging
    // buffers and retired textures are released once the frames in flight
    // have passed. Called by the pass's execute step, so a graph that was
    // built but never recorded neither ages the queue nor loses an upload.
    void advance_frame();

    // The copies sync() queued since the last call, for the frame being
    // recorded (taken at execution, not at graph build: a graph that never
    // runs leaves them queued for the next one).
    [[nodiscard]] std::vector<Upload> take_uploads();

    // Records `uploads` into `cmd`: the image goes to TRANSFER_DST, receives
    // the copy and returns to SHADER_READ_ONLY (synchronization2 barriers).
    static void record(VkCommandBuffer cmd, std::span<const Upload> uploads);

    // The descriptor set sampling texture `id`; null for an unknown id.
    [[nodiscard]] const rhi::DescriptorBuffer* descriptor(std::uint64_t id) const;

    // A fresh descriptor set of the pass's layout (the viewport image's).
    [[nodiscard]] std::expected<rhi::DescriptorBuffer, core::Error> new_descriptor();

    [[nodiscard]] VkDescriptorSetLayout layout_handle() const { return layout_.handle(); }
    [[nodiscard]] std::uint32_t texture_slot() const { return slots_[0]; }
    [[nodiscard]] std::uint32_t sampler_slot() const { return slots_[1]; }
    [[nodiscard]] VkSampler sampler() const { return sampler_.handle(); }
    [[nodiscard]] std::size_t texture_count() const { return entries_.size(); }
    // Staging buffers and destroyed textures still waiting for the frames in flight.
    [[nodiscard]] std::size_t retired_count() const { return retired_.size(); }

    // Frames a texture ImGui wants destroyed must have been unused before the
    // GPU resources go (ImGui's own rule for backends: the frames in flight).
    static constexpr int unused_frames_before_destroy = 3;

private:
    struct Entry {
        rhi::GpuImage         image;
        rhi::ImageView        view;
        rhi::DescriptorBuffer descriptor;
        std::uint64_t         id = 0;
    };

    ImGuiTextures(const rhi::Device& device, rhi::GpuAllocator& allocator,
                  const rhi::DescriptorBufferFunctions& fns, rhi::DescriptorSetLayout layout,
                  std::array<std::uint32_t, 2> slots, rhi::Sampler sampler);

    [[nodiscard]] std::expected<void, core::Error> create_texture(ImTextureData& tex);
    [[nodiscard]] std::expected<void, core::Error> update_texture(ImTextureData& tex);
    void destroy_texture(ImTextureData& tex);
    // Packs the RGBA texels of `tex` inside [x, x + w) x [y, y + h) into a
    // new staging buffer (an Alpha8 texture becomes white with that alpha).
    [[nodiscard]] std::expected<rhi::GpuBuffer, core::Error>
    stage(const ImTextureData& tex, int x, int y, int w, int h);

    const rhi::Device*           device_ = nullptr; // non-owning
    rhi::GpuAllocator*           allocator_ = nullptr;
    rhi::DescriptorBufferFunctions fns_{};
    rhi::DescriptorSetLayout     layout_;
    std::array<std::uint32_t, 2> slots_{};
    rhi::Sampler                 sampler_;

    std::unordered_map<std::uint64_t, std::unique_ptr<Entry>> entries_; // by texture id
    std::uint64_t                next_id_ = first_texture_id;
    std::vector<Upload>          pending_;
    std::vector<rhi::GpuBuffer>  pending_staging_; // behind pending_, released with the frame
    core::DeferredReleaseQueue   retired_{2};
    std::uint64_t                frame_ = 0; // frames recorded (advance_frame)
};

} // namespace engine::renderer
