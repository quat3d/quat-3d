#pragma once

// CPU mirror of assets/shaders/lib/standing_water.slang (ROADMAP R14.1;
// issues #202, #255): where rain water stands on the ground. The lighting
// pass's puddles and the grass generator's thinning both evaluate the Slang
// module; tests compare them against these functions. Keep the two in step.

#include <glm/glm.hpp>

namespace engine::renderer::standing_water {

// What the ground says about water at a point (GroundWater in the shader):
// concavity -1 crest .. 1 hollow, flow 0 dry .. 1 water collects, and how far
// the point lies on the terrain those describe (0 = off it: the R13.1 noise
// field).
struct GroundWater {
    float concavity = 0.0F;
    float flow = 0.0F;
    float terrain = 0.0F;
};

inline constexpr float k_shore = 0.06F; // PUDDLE_SHORE
inline constexpr float k_mud = 0.05F;   // PUDDLE_MUD

[[nodiscard]] float hash(glm::vec2 p);
[[nodiscard]] float noise(glm::vec2 p);

// From a terrain attribute texel (r = concavity * 0.5 + 0.5, g = flow).
[[nodiscard]] GroundWater from_attributes(glm::vec2 rg, float terrain);

[[nodiscard]] float noise_height(glm::vec2 xz);
[[nodiscard]] float terrain_height(glm::vec2 xz, const GroundWater& g);
[[nodiscard]] float height(glm::vec2 xz, const GroundWater& g);
[[nodiscard]] float flatness(float normal_y);
[[nodiscard]] float depth(float level, glm::vec2 xz, const GroundWater& g);
// 0 dry .. 1 open still water.
[[nodiscard]] float cover(float level, float normal_y, glm::vec2 xz, const GroundWater& g);
// Share of grass growing here (1 dry).
[[nodiscard]] float grass_keep(float level, float normal_y, glm::vec2 xz, const GroundWater& g);

} // namespace engine::renderer::standing_water
