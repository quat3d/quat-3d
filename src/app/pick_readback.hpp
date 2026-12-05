#pragma once

// PickReadback — render.pick's frame side (ROADMAP A14.1, #333): records the
// pick pass for one query into a frame's graph and decodes the slot's
// readback once its fence has signalled. One per frame-in-flight slot,
// owned by FrameRenderer. No remote types: the player without remote control
// links it too (it never gets a query there).

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "app/gpu_pick.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/pick.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace engine::rhi {
class RenderGraph;
} // namespace engine::rhi

namespace engine::renderer {
class MeshPass;
class TerrainPass;
} // namespace engine::renderer

namespace quat::app {

// One point to pick on the coming frame: a normalised viewport position
// (origin top-left), and the requester's ticket.
struct PickQuery {
    std::uint64_t ticket = 0;
    float         u = 0.5F;
    float         v = 0.5F;
};

// What the frame showed there.
struct PickAnswer {
    std::uint64_t                               ticket = 0;
    std::optional<engine::renderer::PickHit>    hit;   // nullopt: nothing (sky)
    engine::renderer::PickOwner                 owner; // the instance's (meshes)
    std::optional<BiomePickHit>                 biome; // a GPU-placed biome instance (owner.object: the biome)
    bool                                        terrain = false;
    bool                                        failed = false; // the pass could not run
};



class PickReadback {
public:
    // Records the pick of `query` into `graph` after the frame's GBuffer
    // (mesh and terrain passes declared): `view_proj` is the camera's
    // unjittered view-projection, `opaque` the list the GBuffer drew and
    // `gpu` what its GPU-sourced draws' records were. False when the
    // readback buffer could not be allocated (the query is then answered as
    // failed by the caller).
    [[nodiscard]] bool add_to_graph(engine::rhi::RenderGraph& graph,
                                    engine::rhi::GpuAllocator& allocator, const PickQuery& query,
                                    VkExtent2D render_extent, const glm::mat4& view_proj,
                                    const glm::vec3& eye,
                                    const engine::renderer::InstancedDrawList& opaque,
                                    engine::renderer::MeshPass& mesh,
                                    engine::renderer::TerrainPass* terrain, GpuPickTable gpu = {});

    // After the slot's fence wait: the answer of the pick this slot carried.
    [[nodiscard]] std::optional<PickAnswer> take();

private:
    engine::rhi::GpuBuffer                   buffer_;
    VkExtent2D                               extent_{1, 1};
    glm::mat4                                pick_vp_{1.0F};
    glm::vec3                                eye_{0.0F};
    std::vector<engine::renderer::PickOwner> owners_;
    GpuPickTable                             gpu_;
    std::optional<std::uint64_t>             ticket_;
};

} // namespace quat::app
