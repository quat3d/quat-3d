#pragma once

// InstanceLodHistory — the persistent per-(view, instance slot) LOD history
// words of one cull role (the camera's GBuffer cull, or the shadow cascades'),
// ROADMAP R9.4.2; the word and the slots are described in instance_lod.hpp.
//
// Shared by that role's frame slots (each frame slot owns its pass and its
// InstanceCuller), so every frame continues the previous frame's history,
// whichever slot recorded it. The cull kernel reads and rewrites each word in
// place; the buffer is imported into each frame's graph with the previous
// frame's compute write as its available scope, so the graph's first barrier
// orders this frame's cull after it (same queue, earlier submission), as
// TaaHistory does for its images.
//
// Growing drops the history (the next frame selects every level afresh) and
// keeps the replaced buffer alive until no frame in flight can use it.

#include <cstdint>
#include <expected>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::renderer {

class InstanceLodHistory {
public:
    InstanceLodHistory(VkDevice device, rhi::GpuAllocator& allocator,
                       std::uint32_t frames_in_flight = 2)
        : device_(device), allocator_(&allocator), frames_in_flight_(frames_in_flight) {}

    InstanceLodHistory(const InstanceLodHistory&) = delete;
    InstanceLodHistory& operator=(const InstanceLodHistory&) = delete;
    InstanceLodHistory(InstanceLodHistory&&) = delete;
    InstanceLodHistory& operator=(InstanceLodHistory&&) = delete;
    ~InstanceLodHistory() = default;

    // This frame's buffer with room for `slots` slots of `views` views,
    // imported into `graph` (zero-filled first when new). Advances the frame
    // counter; call once per frame. `slots` 0 returns an invalid handle.
    struct Frame {
        rhi::ResourceHandle buffer{};
        VkDeviceAddress     address = 0;
        VkDeviceSize        bytes = 0;
        std::uint32_t       slots = 0;  // per view (the kernel's stride)
        std::uint32_t       frame = 0;  // the history's frame counter
    };
    [[nodiscard]] std::expected<Frame, core::Error>
    begin_frame(rhi::RenderGraph& graph, std::uint32_t slots, std::uint32_t views);

    [[nodiscard]] std::uint32_t frame() const { return frame_; }
    // Slots per view of the current buffer (the kernel's stride).
    [[nodiscard]] std::uint32_t slots() const { return slots_; }

private:
    VkDevice           device_ = VK_NULL_HANDLE;
    rhi::GpuAllocator* allocator_ = nullptr; // non-owning
    std::uint32_t      frames_in_flight_ = 2;
    rhi::GpuBuffer     buffer_;
    std::uint32_t      slots_ = 0;
    std::uint32_t      views_ = 0;
    bool               written_ = false; // a previous frame's cull wrote it
    std::uint32_t      frame_ = 0;
    std::vector<std::pair<rhi::GpuBuffer, std::uint32_t>> retired_; // (buffer, frame retired)
};

} // namespace engine::renderer
