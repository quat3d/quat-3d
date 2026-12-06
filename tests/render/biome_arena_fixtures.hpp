#pragma once

// Shared by the GPU biome arena tests (biome_arena_gpu_test.cpp,
// biome_wind_gpu_test.cpp): two recipes' models, a placement pass and arena
// rig, and frames as the application runs them.

#include <cstdint>
#include <expected>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "engine/core/error.hpp"
#include "engine/renderer/biome_arena.hpp"
#include "engine/renderer/biome_place_pass.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/biome_fixtures.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace quat::test::biome {

inline constexpr std::uint64_t k_salt = 7;

// Two recipes' models: trees of two parts (a trunk scaled up, a crown
// lifted and turned), shrubs of one.
inline std::vector<r::BiomeArenaRecipe> recipes(const engine::asset::MeshAsset* mesh) {
    r::BiomeArenaRecipe trees;
    trees.revision = 1;
    trees.parts.push_back({mesh, nullptr, glm::scale(glm::mat4(1.0F), glm::vec3(0.4F, 3.0F, 0.4F))});
    glm::mat4 crown = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 4.0F, 0.0F));
    crown = glm::rotate(crown, 0.7F, glm::vec3(0.3F, 1.0F, 0.0F));
    trees.parts.push_back({mesh, nullptr, glm::scale(crown, glm::vec3(2.0F, 1.5F, 2.5F))});
    r::BiomeArenaRecipe shrubs;
    shrubs.revision = 2;
    shrubs.parts.push_back({mesh, nullptr, glm::mat4(1.0F)});
    return {trees, shrubs};
}

inline std::vector<std::uint32_t> part_counts(const std::vector<r::BiomeArenaRecipe>& rs) {
    std::vector<std::uint32_t> out;
    for (const auto& rc : rs) out.push_back(static_cast<std::uint32_t>(rc.parts.size()));
    return out;
}

struct Rig {
    r::BiomePlacePass pass;
    r::BiomeArena     arena;
    r::LodSlots       lod;
};

inline std::expected<Rig, engine::core::Error> make_rig(quat::test::GpuContext& g, std::uint32_t arena_chunks) {
    auto pass = r::BiomePlacePass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!pass) return std::unexpected(pass.error());
    auto arena = r::BiomeArena::create(g.device, g.allocator, g.cache, g.shader_dir, {.capacity_chunks = arena_chunks});
    if (!arena) return std::unexpected(arena.error());
    pass->set_arena_budget(arena_chunks);
    return Rig{std::move(*pass), std::move(*arena), {}};
}

// One frame as the application runs it (biome_runtime.cpp), waited on.
inline bool frame(quat::test::GpuContext& g, Rig& rig, const s::Biome* b, glm::vec3 camera, const Tiles& tiles,
           const std::vector<r::BiomeArenaRecipe>& rs) {
    rig.lod.begin_frame();
    const std::vector<std::uint32_t> parts = part_counts(rs);
    if (!rig.pass.prepare(b, 1, camera, tiles.gpu, parts)) return false;
    if (!rig.arena.prepare(rig.pass, rs, k_salt, rig.lod)) return false;
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle h = rig.pass.add_to_graph(graph);
    (void)rig.arena.add_to_graph(graph, h, rhi::buffer_device_address(g.device.handle(), rig.pass.instances()),
                                 rig.pass.instances().size());
    if (!graph.compile()) return false;
    return quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); }).has_value();
}

// Frames until every resident job is placed and every placed job expanded.
inline bool settle(quat::test::GpuContext& g, Rig& rig, const s::Biome& b, glm::vec3 camera, const Tiles& tiles,
            const std::vector<r::BiomeArenaRecipe>& rs) {
    for (int i = 0; i < 60; ++i) {
        if (!frame(g, rig, &b, camera, tiles, rs)) return false;
        const auto& st = rig.pass.stats();
        if (i > 4 && st.counting == 0 && st.writing == 0 && st.placed == st.jobs - st.dropped &&
            rig.arena.stats().expanding == 0 && rig.arena.stats().waiting == 0) {
            return true;
        }
    }
    return false;
}

} // namespace quat::test::biome
