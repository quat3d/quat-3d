#pragma once

// Private to TerrainPass (terrain_pass.cpp, terrain_pick.cpp).

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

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

} // namespace engine::renderer::terrain_detail
