#pragma once

// Parallax occlusion mapping, CPU reference (ROADMAP R28) of
// assets/shaders/lib/parallax.slang: the same frame, step counts, linear
// search with a secant refinement (Tatarchuk, GDC 2006) and soft
// self-shadow, step for step. tests/render/parallax_gpu_test.cpp runs the
// shader through parallax_probe.slang and compares.
//
// Units and conventions: engine/asset/material_parallax.hpp.

#include <functional>

#include <glm/glm.hpp>

namespace engine::renderer {

inline constexpr float parallax_min_steps = 8.0F;
inline constexpr float parallax_max_steps = 32.0F;
inline constexpr float parallax_min_shadow_steps = 4.0F;
inline constexpr float parallax_max_shadow_steps = 16.0F;
inline constexpr float parallax_shadow_sharpness = 16.0F;
inline constexpr float parallax_fade_lod_start = 3.0F;
inline constexpr float parallax_fade_lod_end = 4.5F;
inline constexpr float parallax_min_cos = 0.05F;

// H(uv) in [0, 1], 1 = top.
using HeightField = std::function<float(glm::vec2)>;

struct ParallaxFrame {
    glm::vec3 grad_u{0.0F};
    glm::vec3 grad_v{0.0F};
    glm::vec3 normal{0.0F, 0.0F, 1.0F};
    float     world_per_uv = 0.0F;
    bool      valid = false;
};

// From screen derivatives of the world position and of TEXCOORD_0 (Schüler).
[[nodiscard]] ParallaxFrame parallax_frame(glm::vec3 dpdx, glm::vec3 dpdy, glm::vec2 duvdx,
                                           glm::vec2 duvdy, glm::vec3 normal);

struct ParallaxParams {
    glm::vec2 uv{0.0F};
    float     scale = 0.0F;
    float     reference = 0.0F;
    float     texels_per_uv = 1.0F;
    float     lod = 0.0F;
    bool      fade_with_lod = true;
};

struct ParallaxHit {
    glm::vec2 uv{0.0F};
    float     depth = 0.0F;
    float     travel = 0.0F; // metres along the ray past the polygon
    float     steps = 0.0F;
    float     scale = 0.0F;
};

[[nodiscard]] float parallax_lod_fade(float lod);
[[nodiscard]] float parallax_step_count(glm::vec2 shift, float cos_view, float texels_per_uv,
                                        float lod);
[[nodiscard]] ParallaxHit parallax_march(const HeightField& field, const ParallaxFrame& f,
                                         glm::vec3 to_eye, const ParallaxParams& p);
[[nodiscard]] float parallax_self_shadow(const HeightField& field, const ParallaxFrame& f,
                                         const ParallaxHit& hit, glm::vec3 to_light,
                                         const ParallaxParams& p);

// The analytic brick field of parallax_probe.slang (BrickField).
[[nodiscard]] float parallax_reference_bricks(glm::vec2 uv);

} // namespace engine::renderer
