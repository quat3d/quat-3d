// Per-entity mesh deformation for one frame (#302): morph targets, then
// skinning. See frame_deform.hpp.

#include "app/frame_deform.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/motion_history.hpp"
#include "engine/rhi/device.hpp"
#include "engine/scene/components.hpp"

namespace quat::app {

namespace {

using engine::asset::MeshAsset;

[[nodiscard]] std::expected<engine::rhi::GpuBuffer, engine::core::Error>
host_buffer(engine::rhi::GpuAllocator& allocator, VkDeviceSize size) {
    return allocator.create_buffer(
        size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

// A deformed vertex output (asset::Vertex) and last frame's positions
// (float4 each), device local.
[[nodiscard]] bool vertex_buffers(engine::rhi::GpuAllocator& allocator, std::uint32_t vertices,
                                  engine::rhi::GpuBuffer& out, engine::rhi::GpuBuffer& previous) {
    auto verts = allocator.create_buffer(
        static_cast<VkDeviceSize>(vertices) * sizeof(engine::asset::Vertex),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO, 0);
    auto prev = allocator.create_buffer(
        static_cast<VkDeviceSize>(vertices) * sizeof(glm::vec4),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO, 0);
    if (!verts || !prev) return false;
    out = std::move(*verts);
    previous = std::move(*prev);
    return true;
}

// Copies `bytes` into a mapped host buffer and flushes it (sequential-write
// host memory may be non-coherent, S1.A15).
void upload(engine::rhi::GpuBuffer& buffer, const void* data, VkDeviceSize bytes, const char* what) {
    std::memcpy(buffer.mapped(), data, bytes);
    if (auto flushed = buffer.flush(0, bytes); !flushed) {
        std::fprintf(stderr, "[warn] %s flush: %s\n", what, flushed.error().message.c_str());
    }
}

// This frame slot's skinning buffers for `entity` (nullptr when allocation
// fails: the caller then draws the undeformed or morphed vertices).
SkinnedEntityGpu* ensure_skin_gpu(DeferredFrame& frame, entt::entity entity, const MeshAsset& mesh,
                                  const DeformContext& ctx, std::uint32_t joint_count) {
    auto it = frame.skin_gpu.find(entity);
    if (it != frame.skin_gpu.end() && it->second.vertex_count == mesh.vertex_count &&
        it->second.joint_count == joint_count) {
        return &it->second;
    }
    const VkDeviceSize joints_size = static_cast<VkDeviceSize>(joint_count) * sizeof(glm::mat4);
    auto joints = host_buffer(*ctx.allocator, joints_size);
    auto prev_joints = host_buffer(*ctx.allocator, joints_size);
    if (!joints || !prev_joints) return nullptr;
    SkinnedEntityGpu g;
    if (!vertex_buffers(*ctx.allocator, mesh.vertex_count, g.skinned_verts, g.prev_positions)) {
        return nullptr;
    }
    g.joints = std::move(*joints);
    g.prev_joints = std::move(*prev_joints);
    g.joints_addr = engine::rhi::buffer_device_address(ctx.device, g.joints);
    g.prev_joints_addr = engine::rhi::buffer_device_address(ctx.device, g.prev_joints);
    g.skinned_addr = engine::rhi::buffer_device_address(ctx.device, g.skinned_verts);
    g.prev_positions_addr = engine::rhi::buffer_device_address(ctx.device, g.prev_positions);
    g.vertex_count = mesh.vertex_count;
    g.joint_count = joint_count;
    frame.skin_gpu[entity] = std::move(g);
    return &frame.skin_gpu[entity];
}

// This frame slot's morph buffers for `entity` (nullptr when allocation fails).
MorphEntityGpu* ensure_morph_gpu(DeferredFrame& frame, entt::entity entity, const MeshAsset& mesh,
                                 const DeformContext& ctx) {
    auto it = frame.morph_gpu.find(entity);
    if (it != frame.morph_gpu.end() && it->second.vertex_count == mesh.vertex_count &&
        it->second.target_count == mesh.morph_target_count) {
        return &it->second;
    }
    const VkDeviceSize weights_size = static_cast<VkDeviceSize>(mesh.morph_target_count) * sizeof(float);
    auto weights = host_buffer(*ctx.allocator, weights_size);
    auto prev_weights = host_buffer(*ctx.allocator, weights_size);
    if (!weights || !prev_weights) return nullptr;
    MorphEntityGpu g;
    if (!vertex_buffers(*ctx.allocator, mesh.vertex_count, g.morphed_verts, g.prev_positions)) {
        return nullptr;
    }
    g.weights = std::move(*weights);
    g.prev_weights = std::move(*prev_weights);
    g.weights_addr = engine::rhi::buffer_device_address(ctx.device, g.weights);
    g.prev_weights_addr = engine::rhi::buffer_device_address(ctx.device, g.prev_weights);
    g.morphed_addr = engine::rhi::buffer_device_address(ctx.device, g.morphed_verts);
    g.prev_positions_addr = engine::rhi::buffer_device_address(ctx.device, g.prev_positions);
    g.vertex_count = mesh.vertex_count;
    g.target_count = mesh.morph_target_count;
    frame.morph_gpu[entity] = std::move(g);
    return &frame.morph_gpu[entity];
}

// Queues the morph of `mesh` by `weights` (one per target; missing ones 0,
// non-finite ones 0) and returns its buffers, with the morphed box in `box`.
// nullptr when the shape is the base mesh this frame and last (all weights
// 0: nothing to morph) or allocation fails.
const MorphEntityGpu* morph(DeferredFrame& frame, entt::entity e, std::uint64_t key,
                            const MeshAsset& mesh, std::span<const float> weights,
                            const DeformContext& ctx, FrameScene& out,
                            std::optional<engine::asset::Aabb>& box) {
    std::vector<float> w(mesh.morph_target_count, 0.0F);
    for (std::size_t t = 0; t < w.size() && t < weights.size(); ++t) {
        w[t] = std::isfinite(weights[t]) ? weights[t] : 0.0F;
    }
    const std::span<const float> prev = ctx.motion->advance_weights(key, w);
    const auto zero = [](float x) { return x == 0.0F; };
    if (std::all_of(w.begin(), w.end(), zero) && std::all_of(prev.begin(), prev.end(), zero)) {
        return nullptr;
    }
    MorphEntityGpu* g = ensure_morph_gpu(frame, e, mesh, ctx);
    if (g == nullptr) return nullptr;
    const VkDeviceSize bytes = w.size() * sizeof(float);
    upload(g->weights, w.data(), bytes, "morph weights");
    upload(g->prev_weights, prev.data(), bytes, "previous morph weights");

    engine::renderer::MorphDispatch d;
    d.vertices_in = engine::rhi::buffer_device_address(ctx.device, mesh.vertex_buffer);
    d.vertices_in_size = static_cast<VkDeviceSize>(mesh.vertex_count) * sizeof(engine::asset::Vertex);
    d.offsets = engine::rhi::buffer_device_address(ctx.device, mesh.morph_offsets);
    d.offsets_size = (static_cast<VkDeviceSize>(mesh.vertex_count) + 1) * sizeof(std::uint32_t);
    d.deltas = engine::rhi::buffer_device_address(ctx.device, mesh.morph_deltas);
    d.deltas_size = static_cast<VkDeviceSize>(mesh.morph_delta_count) * sizeof(engine::asset::MorphDelta);
    d.weights = g->weights_addr;
    d.weights_size = bytes;
    d.prev_weights = g->prev_weights_addr;
    d.vertices_out = g->morphed_addr;
    d.vertices_out_size = d.vertices_in_size;
    d.prev_positions_out = g->prev_positions_addr;
    d.prev_positions_out_size = static_cast<VkDeviceSize>(mesh.vertex_count) * sizeof(glm::vec4);
    d.vertex_count = mesh.vertex_count;
    out.morph_dispatches.push_back(d);
    g->used_frame = ctx.frame_number;
    box = engine::asset::morphed_bounds(mesh.bounds, mesh.morph_target_bounds, w);
    return g;
}

// Queues the skinning of `mesh` (its morphed vertices when `morphed` is set)
// and points `item` at the result. False when the buffers cannot be had.
bool skin(DeferredFrame& frame, entt::entity e, std::uint64_t key, const MeshAsset& mesh,
          const engine::scene::SkinnedMesh& sm, const MorphEntityGpu* morphed,
          const DeformContext& ctx, engine::renderer::DrawItem& item, FrameScene& out) {
    SkinnedEntityGpu* g =
        ensure_skin_gpu(frame, e, mesh, ctx, static_cast<std::uint32_t>(sm.joint_matrices.size()));
    if (g == nullptr) return false;
    const VkDeviceSize joint_bytes = sm.joint_matrices.size() * sizeof(glm::mat4);
    const std::span<const glm::mat4> prev_palette = ctx.motion->advance_palette(key, sm.joint_matrices);
    upload(g->joints, sm.joint_matrices.data(), joint_bytes, "joint matrix");
    upload(g->prev_joints, prev_palette.data(), joint_bytes, "previous joint matrix");

    engine::renderer::SkinDispatch d;
    d.vertices_in = morphed != nullptr ? morphed->morphed_addr
                                       : engine::rhi::buffer_device_address(ctx.device, mesh.vertex_buffer);
    d.vertices_in_size = static_cast<VkDeviceSize>(mesh.vertex_count) * sizeof(engine::asset::Vertex);
    d.skin = engine::rhi::buffer_device_address(ctx.device, mesh.skin_buffer);
    d.skin_size = static_cast<VkDeviceSize>(mesh.vertex_count) * sizeof(engine::asset::SkinVertex);
    d.joints = g->joints_addr;
    d.joints_size = static_cast<VkDeviceSize>(g->joint_count) * sizeof(glm::mat4);
    d.vertices_out = g->skinned_addr;
    d.vertices_out_size = static_cast<VkDeviceSize>(g->vertex_count) * sizeof(engine::asset::Vertex);
    d.vertex_count = mesh.vertex_count;
    d.prev_joints = g->prev_joints_addr;
    d.prev_positions_out = g->prev_positions_addr;
    d.prev_positions_out_size = static_cast<VkDeviceSize>(g->vertex_count) * sizeof(glm::vec4);
    if (morphed != nullptr) {
        d.prev_vertices_in = morphed->prev_positions_addr;
        d.prev_vertices_in_size = d.prev_positions_out_size;
    }
    out.dispatches.push_back(d);
    g->used_frame = ctx.frame_number;
    item.skinned_vertices = g->skinned_verts.handle();
    item.prev_positions = g->prev_positions_addr;
    // Skinned vertices are already in skin space (glTF ignores the mesh node
    // transform), so draw them with an identity model.
    item.model = glm::mat4(1.0F);
    item.prev_model = glm::mat4(1.0F);
    return true;
}

} // namespace

void deform_draw(DeferredFrame& frame, const entt::registry& registry, entt::entity e,
                 std::uint64_t key, const DeformContext& ctx, engine::renderer::DrawItem& item,
                 FrameScene& out) {
    if (item.mesh == nullptr) return;
    const MeshAsset& mesh = *item.mesh;
    const MorphEntityGpu* morphed = nullptr;
    std::optional<engine::asset::Aabb> box;
    if (mesh.morphed()) {
        if (const auto* mw = registry.try_get<engine::scene::MorphWeights>(e)) {
            morphed = morph(frame, e, key, mesh, mw->weights, ctx, out, box);
        }
    }
    const auto* sm = registry.try_get<engine::scene::SkinnedMesh>(e);
    if (mesh.skinned() && sm != nullptr && !sm->joint_matrices.empty() &&
        skin(frame, e, key, mesh, *sm, morphed, ctx, item, out)) {
        return;
    }
    if (morphed != nullptr) { // unskinned: draw the morphed vertices in the model's frame
        item.skinned_vertices = morphed->morphed_verts.handle();
        item.prev_positions = morphed->prev_positions_addr;
        item.bounds = box;
    }
}

void prune_deform_buffers(DeferredFrame& frame, std::uint64_t frame_number) {
    std::erase_if(frame.morph_gpu, [&](const auto& kv) { return kv.second.used_frame != frame_number; });
    std::erase_if(frame.skin_gpu, [&](const auto& kv) { return kv.second.used_frame != frame_number; });
}

} // namespace quat::app
