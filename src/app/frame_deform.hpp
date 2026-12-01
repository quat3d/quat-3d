#pragma once

// Per-entity mesh deformation for one frame (#302): morph targets
// (MorphPass), then skinning (SkinningPass), in that order (glTF 2.0
// 3.7.2.2). Fills a draw item's deformed vertex buffer, previous positions
// (velocity) and bounds, and queues the frame's compute dispatches.

#include <cstdint>

#include <entt/entity/fwd.hpp>
#include <vulkan/vulkan.h>

#include "app/frame_renderer.hpp"

namespace engine::renderer {
class MotionHistory;
struct DrawItem;
} // namespace engine::renderer

namespace quat::app {

struct DeformContext {
    VkDevice                        device = VK_NULL_HANDLE;
    engine::rhi::GpuAllocator*      allocator = nullptr;
    engine::renderer::MotionHistory* motion = nullptr;
    std::uint64_t                   frame_number = 0;
};

// Points `item` (entity `e`'s draw; `key` its motion-history key) at its
// morphed and/or skinned vertices and queues the dispatches into `out`.
// Leaves `item` drawing the base mesh when there is nothing to deform or a
// buffer cannot be allocated.
void deform_draw(DeferredFrame& frame, const entt::registry& registry, entt::entity e,
                 std::uint64_t key, const DeformContext& ctx, engine::renderer::DrawItem& item,
                 FrameScene& out);

// Releases the slot's deformation buffers of entities `deform_draw` did not
// touch in frame `frame_number` (despawned, hidden or no longer deformed).
// Safe once the slot's fence was waited (the buffers are idle).
void prune_deform_buffers(DeferredFrame& frame, std::uint64_t frame_number);

} // namespace quat::app
