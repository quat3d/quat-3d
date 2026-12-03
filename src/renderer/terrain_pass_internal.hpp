#pragma once

// Private to TerrainPass (terrain_pass.cpp, terrain_pick.cpp,
// terrain_pass_material.cpp, terrain_shadow.cpp).

#include <array>
#include <cstddef>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/rhi/shader_reflection.hpp"

namespace engine::renderer::terrain_detail {

// Mirrors PushConstants in terrain.slang (192 bytes).
struct TerrainDrawPush {
    glm::mat4  view_proj{1.0F};      // jittered, camera-relative
    glm::mat4  prev_view_proj{1.0F}; // last frame, unjittered, camera-relative
    glm::vec4  camera{0.0F};         // xyz camera world position, w snowline m
    glm::vec4  shade{0.0F};          // x rock slope (n.y), y radians per pixel
    glm::vec4  motion{0.0F};         // xy this frame's jitter (NDC)
    glm::uvec4 draw{0U};             // x view, y bucket
};
static_assert(sizeof(TerrainDrawPush) == 192, "must match terrain.slang PushConstants");

inline constexpr VkShaderStageFlags kStages =
    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

// terrain.slang's per-tile set (one per bucket): heightmap, clamp sampler,
// edit paint (G19), attributes, material constants, the three layer arrays,
// wrap sampler. Bound by name; TileSlot indexes TerrainPass::tile_slots_.
enum TileSlot : std::size_t {
    t_heightmap, t_sampler, t_paint, t_attributes, t_material, t_albedo, t_normal, t_packed,
    t_wrap, t_count
};
inline constexpr std::array<rhi::BindingRequest, t_count> kTileResources{{
    {"g_heightmap", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_paint", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_attributes", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_material", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_albedo", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_normal", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_packed", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_wrap", VK_DESCRIPTOR_TYPE_SAMPLER},
}};

} // namespace engine::renderer::terrain_detail
