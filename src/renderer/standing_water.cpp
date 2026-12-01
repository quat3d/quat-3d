// CPU mirror of lib/standing_water.slang (see engine/renderer/standing_water.hpp).

#include "engine/renderer/standing_water.hpp"

#include <algorithm>
#include <cmath>

namespace engine::renderer::standing_water {

namespace {

[[nodiscard]] float frac(float x) { return x - std::floor(x); }
[[nodiscard]] float saturate(float x) { return std::clamp(x, 0.0F, 1.0F); }
[[nodiscard]] float smoothstep(float e0, float e1, float x) {
    const float t = saturate((x - e0) / (e1 - e0));
    return t * t * (3.0F - 2.0F * t);
}
[[nodiscard]] float lerp(float a, float b, float t) { return a + (b - a) * t; }

} // namespace

float hash(glm::vec2 p) {
    glm::vec3 q(frac(p.x * 0.1031F), frac(p.y * 0.1031F), frac(p.x * 0.1031F));
    q += glm::dot(q, glm::vec3(q.y, q.z, q.x) + 33.33F);
    return frac((q.x + q.y) * q.z);
}

float noise(glm::vec2 p) {
    const glm::vec2 i(std::floor(p.x), std::floor(p.y));
    const glm::vec2 f = p - i;
    const glm::vec2 u = f * f * (3.0F - 2.0F * f);
    return lerp(lerp(hash(i), hash(i + glm::vec2(1, 0)), u.x),
                lerp(hash(i + glm::vec2(0, 1)), hash(i + glm::vec2(1, 1)), u.x), u.y);
}

GroundWater from_attributes(glm::vec2 rg, float terrain) {
    return {rg.x * 2.0F - 1.0F, rg.y, saturate(terrain)};
}

float noise_height(glm::vec2 xz) {
    const float macro = noise(xz * 0.09F + glm::vec2(31.7F, 11.3F));
    const float local = noise(xz * 0.45F) * 0.6F + noise(xz * 1.3F + 7.1F) * 0.4F;
    return saturate(0.5F + (local * 0.65F + macro * 0.35F - 0.5F) * 2.0F);
}

float terrain_height(glm::vec2 xz, const GroundWater& g) {
    const float basin = smoothstep(0.02F, 0.4F, g.concavity);
    const float channel = smoothstep(0.35F, 0.85F, g.flow);
    const float collect = saturate(basin + 0.85F * channel);
    const float shore = noise(xz * 0.45F) * 0.6F + noise(xz * 1.3F + 7.1F) * 0.4F;
    return saturate(1.0F - collect + (shore - 0.5F) * 0.3F);
}

float height(glm::vec2 xz, const GroundWater& g) {
    if (g.terrain <= 0.0F) return noise_height(xz);
    if (g.terrain >= 1.0F) return terrain_height(xz, g);
    return lerp(noise_height(xz), terrain_height(xz, g), g.terrain);
}

float flatness(float normal_y) { return smoothstep(0.94F, 0.985F, normal_y); }

float depth(float level, glm::vec2 xz, const GroundWater& g) { return level - height(xz, g); }

float cover(float level, float normal_y, glm::vec2 xz, const GroundWater& g) {
    if (level <= 0.0F) return 0.0F;
    const float flat = flatness(normal_y);
    if (flat <= 0.0F) return 0.0F;
    return flat * smoothstep(0.0F, k_shore, depth(level, xz, g));
}

float grass_keep(float level, float normal_y, glm::vec2 xz, const GroundWater& g) {
    if (level <= 0.0F) return 1.0F;
    const float flat = flatness(normal_y);
    if (flat <= 0.0F) return 1.0F;
    return 1.0F - flat * smoothstep(-k_mud, k_shore * 0.5F, depth(level, xz, g));
}

} // namespace engine::renderer::standing_water
