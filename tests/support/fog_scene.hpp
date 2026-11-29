#pragma once

// Scenes and CPU references shared by the froxel fog tests (R13.3): a camera
// looking at a wall of constant depth through a medium lit only by a flat
// ambient, so the composite has the closed form
//   L = B T + albedo A (1 - T),  T = exp(-tau)
// whatever the density profile (the in-scattering of a uniformly lit medium
// integrates to albedo A (1 - T)); only the optical depth tau depends on it.

#include <cmath>
#include <cstdint>

#include <glm/glm.hpp>

#include "support/volumetrics_harness.hpp"

namespace quat::test {

inline constexpr glm::vec3 k_fog_background{0.2F, 0.5F, 1.0F};
inline constexpr glm::vec3 k_fog_ambient{0.6F, 0.6F, 0.6F};

// A camera looking straight down -Z at a wall (constant depth buffer).
[[nodiscard]] inline VolumetricsScene fog_scene(float density, float depth) {
    VolumetricsScene s;
    s.atmosphere = false;
    s.fog = true;
    s.camera = {0.0F, 2.0F, 0.0F};
    s.target = {0.0F, 2.0F, -10.0F};
    s.scene_depth = depth;
    s.background = glm::vec4(k_fog_background, 1.0F);
    s.media.extinction = density;
    s.media.height_falloff = 0.0F; // uniform
    s.media.base_height_m = 1000.0F;
    s.media.albedo = glm::vec3(0.9F);
    s.media.ambient = k_fog_ambient;
    s.media.max_distance_m = 400.0F;
    s.media.sun_radiance = glm::vec3(0.0F);
    return s;
}

// Distance from the camera to the wall at the image centre for depth `z`
// (the harness's projection: near 0.1, far 5000).
[[nodiscard]] inline float wall_distance(float z) {
    const float n = 0.1F;
    const float f = 5000.0F;
    return n * f / (f - z * (f - n)); // inverse of the [0, 1] perspective depth
}

// The depth-buffer value of a wall at view distance `d` on the axis.
[[nodiscard]] inline float depth_at(float d) {
    const float n = 0.1F;
    const float f = 5000.0F;
    return (f - n * f / d) / (f - n);
}

// Mean of the 5x5 pixels around the image centre.
[[nodiscard]] inline glm::vec3 centre(const HostImage& img) {
    glm::vec3 sum(0.0F);
    const glm::uvec2 c = img.centre();
    for (std::uint32_t y = c.y - 2; y <= c.y + 2; ++y) {
        for (std::uint32_t x = c.x - 2; x <= c.x + 2; ++x) sum += glm::vec3(img.rgba16f(x, y));
    }
    return sum / 25.0F;
}

// The view ray of pixel (x, y) as the composite reconstructs it: unit
// direction and distance to the scene depth.
struct PixelRay {
    glm::vec3 dir{0.0F};
    float     dist = 0.0F;
};

[[nodiscard]] inline PixelRay pixel_ray(const VolumetricsScene& scene, std::uint32_t x,
                                        std::uint32_t y) {
    const glm::mat4 inv = glm::inverse(scene_view_proj(scene));
    const glm::vec2 uv{(static_cast<float>(x) + 0.5F) / static_cast<float>(scene.extent.width),
                       (static_cast<float>(y) + 0.5F) / static_cast<float>(scene.extent.height)};
    const glm::vec4 h = inv * glm::vec4(uv * 2.0F - 1.0F, scene.scene_depth, 1.0F);
    const glm::vec3 to_p = glm::vec3(h) / h.w - scene.camera;
    return {glm::normalize(to_p), glm::length(to_p)};
}

// Optical depth of the height fog (FogMedia's profile: constant at and below
// the base, exponential above it) along a ray, by the midpoint rule.
[[nodiscard]] inline double height_fog_tau(const engine::renderer::FogMedia& m, float y0,
                                           float dir_y, float dist, int steps = 20000) {
    const double dt = static_cast<double>(dist) / steps;
    double tau = 0.0;
    for (int i = 0; i < steps; ++i) {
        const double y = y0 + dir_y * (i + 0.5) * dt;
        tau += m.extinction *
               std::exp(-static_cast<double>(m.height_falloff) *
                        std::max(y - static_cast<double>(m.base_height_m), 0.0)) *
               dt;
    }
    return tau;
}

// The ambient-lit composite of the 5x5 centre pixels for a height-fog scene:
// the CPU counterpart of centre(composite) (flat ambient `ambient`, scaled by
// the scene's pre-exposure as the passes store it).
[[nodiscard]] inline glm::vec3 ambient_fog_reference(const VolumetricsScene& s,
                                                     const glm::vec3& ambient) {
    glm::vec3 sum(0.0F);
    const std::uint32_t cx = s.extent.width / 2;
    const std::uint32_t cy = s.extent.height / 2;
    for (std::uint32_t y = cy - 2; y <= cy + 2; ++y) {
        for (std::uint32_t x = cx - 2; x <= cx + 2; ++x) {
            const PixelRay r = pixel_ray(s, x, y);
            const float t =
                static_cast<float>(std::exp(-height_fog_tau(s.media, s.camera.y, r.dir.y, r.dist)));
            sum += glm::vec3(s.background) * t +
                   s.media.albedo * ambient * s.pre_exposure * (1.0F - t);
        }
    }
    return sum / 25.0F;
}

} // namespace quat::test
