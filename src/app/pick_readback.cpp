// render.pick's frame side — see pick_readback.hpp.

#include "app/pick_readback.hpp"

#include <utility>

#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/pick_pass.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"

namespace quat::app {

namespace r = engine::renderer;

bool PickReadback::add_to_graph(engine::rhi::RenderGraph& graph,
                                engine::rhi::GpuAllocator& allocator, const PickQuery& query,
                                VkExtent2D render_extent, const glm::mat4& view_proj,
                                const glm::vec3& eye, const r::InstancedDrawList& opaque,
                                r::MeshPass& mesh, r::TerrainPass* terrain, GpuPickTable gpu) {
    ticket_.reset();
    // A point pick: the view's pixel under (u, v), as a 1x1 region. A
    // rectangle (G21.1 box selection) is the same passes with a larger
    // region (pick_max_extent per side) and distinct_pick_ids on the readback.
    const r::PickRegion region =
        r::pick_pixel(query.u, query.v, render_extent.width, render_extent.height);
    extent_ = VkExtent2D{region.width, region.height};
    const VkDeviceSize bytes = r::pick_readback_bytes(extent_);
    if (buffer_.handle() == VK_NULL_HANDLE || buffer_.size() < bytes) {
        auto buf = allocator.create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                           VMA_MEMORY_USAGE_AUTO,
                                           VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                               VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!buf) return false;
        buffer_ = std::move(*buf);
    }
    // The pick pipelines are created on the first pick; one that cannot be
    // fails this pick, before anything is added to the graph.
    if (!mesh.prepare_pick()) return false;
    if (terrain != nullptr && !terrain->prepare_pick()) return false;
    pick_vp_ = r::pick_view_proj(view_proj, render_extent.width, render_extent.height, region);
    eye_ = eye;
    // The ids index the frame's instance list: keep its owners until the
    // readback lands (the list itself is rebuilt next frame).
    owners_ = opaque.owners.size() == opaque.instances.size()
                  ? opaque.owners
                  : std::vector<r::PickOwner>(opaque.instances.size());
    gpu_ = std::move(gpu);
    const r::PickTargets targets = r::add_pick_targets(graph, extent_);
    // Prepared above: these cannot fail now.
    (void)mesh.add_pick_to_graph(graph, targets, pick_vp_);
    if (terrain != nullptr) (void)terrain->add_pick_to_graph(graph, targets, pick_vp_);
    r::add_pick_readback(graph, targets, buffer_.handle());
    ticket_ = query.ticket;
    return true;
}

std::optional<PickAnswer> PickReadback::take() {
    if (!ticket_) return std::nullopt;
    PickAnswer answer;
    answer.ticket = *std::exchange(ticket_, std::nullopt);
    if (buffer_.mapped() == nullptr) return answer;
    (void)buffer_.invalidate_mapped(); // non-coherent memory
    // The point pick's one texel (the region's centre for a rectangle).
    const std::uint32_t tx = extent_.width / 2;
    const std::uint32_t ty = extent_.height / 2;
    const r::PickTexel texel = r::read_pick_texel(buffer_.mapped(), extent_, tx, ty);
    answer.hit = r::decode_pick_texel(texel, tx, ty, extent_.width, extent_.height, pick_vp_, eye_);
    if (answer.hit) {
        if (texel.id == r::pick_id_terrain) {
            answer.terrain = true;
        } else if (texel.id - 1U < owners_.size()) {
            answer.owner = owners_[texel.id - 1U];
        } else if (auto biome = resolve_gpu_pick(texel.id, owners_.size(), gpu_)) {
            answer.owner.object = gpu_.object;
            answer.biome = std::move(biome);
        }
    }
    return answer;
}

} // namespace quat::app
