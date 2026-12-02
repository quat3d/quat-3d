#pragma once

// The pick pass's render-graph pieces (render.pick, pick.hpp): its targets
// and the copy of the picked region into a host-visible buffer. The geometry
// is drawn by MeshPass::add_pick_to_graph and TerrainPass::add_pick_to_graph,
// each loading what the previous one wrote (the first clears).

#include <cstdint>

#include <vulkan/vulkan.h>

#include "engine/renderer/pick.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::renderer {

struct PickTargets {
    rhi::ResourceHandle id;     // pick_id_format
    rhi::ResourceHandle normal; // pick_normal_format
    rhi::ResourceHandle depth;  // pick_depth_format
    VkExtent2D          extent{1, 1};
};

// Declares the transient pick targets (the region's size, at most
// pick_max_extent per side) and a pass clearing them to "nothing".
[[nodiscard]] PickTargets add_pick_targets(rhi::RenderGraph& graph, VkExtent2D extent);

// Bytes of the readback of a region of `extent`: three planes, ids (uint32),
// then normals (vec4), then depths (float), each starting at a multiple of
// its texel size (a copy's buffer offset must be).
[[nodiscard]] VkDeviceSize pick_readback_bytes(VkExtent2D extent);

// Copies the targets into `buffer` (host-visible, at least
// pick_readback_bytes, owned by the caller per frame slot) and makes the
// copy visible to the host; read it after the frame's fence.
void add_pick_readback(rhi::RenderGraph& graph, const PickTargets& targets, VkBuffer buffer);

// Reads texel (x, y) back from a mapped readback of a region of `extent`.
[[nodiscard]] PickTexel read_pick_texel(const void* mapped, VkExtent2D extent, std::uint32_t x,
                                        std::uint32_t y);

} // namespace engine::renderer
