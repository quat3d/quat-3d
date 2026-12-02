#pragma once

// A CPU path tracer for scenes of axis-aligned diffuse boxes under a sun
// and a uniform sky: the ground truth the GI tests compare the radiance
// cache against (#413). The dense-probe reference those tests used before
// shares the tracer's own biases (voxelisation, hit shading); this one shares
// nothing with the GPU path.
//
// Standard unidirectional path tracing (Kajiya, "The Rendering Equation",
// SIGGRAPH 1986) with next-event estimation of the sun, cosine-weighted
// hemisphere sampling (Malley's method) and Russian roulette (Arvo & Kirk,
// "Particle Transport and Image Synthesis", SIGGRAPH 1990).

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace quat::test::gi {

struct TracedBox {
    glm::vec3 lo;
    glm::vec3 hi;
    glm::vec3 albedo;
};

struct TracedScene {
    std::vector<TracedBox> boxes;
    glm::vec3 sun_to{0.0F, 1.0F, 0.0F};   // unit, toward the sun
    glm::vec3 sun_irradiance{0.0F};       // at normal incidence
    glm::vec3 sky{0.0F};                  // uniform sky radiance
};

// The first surface along a ray (box -1: none).
struct SurfacePoint {
    glm::vec3 position{0.0F};
    glm::vec3 normal{0.0F};
    int       box = -1;
};
[[nodiscard]] SurfacePoint first_hit(const TracedScene& scene, const glm::vec3& origin,
                                     const glm::vec3& dir);

// E / pi at `p` around `n` from everything except the direct sun: the sky
// and every diffuse bounce (sun-lit surfaces included). This is what the
// radiance cache's irradiance() returns. Deterministic for a given seed.
[[nodiscard]] glm::vec3 reference_indirect(const TracedScene& scene, const glm::vec3& p,
                                           const glm::vec3& n, int paths,
                                           std::uint32_t seed = 1U);

} // namespace quat::test::gi
