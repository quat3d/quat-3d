#pragma once

// CPU reference of the atmosphere's media and of the aerial perspective
// integration (ROADMAP R27.4; lib/atmosphere.slang, lib/fog.slang and
// atmos_aerial.slang mirror these). Tests use it to check the GPU volume
// against an independent integration, and to bound the discretisation the
// GPU march uses (two midpoint sub-steps per slice) against a converged one.
// Units: km for atmosphere distances and radii, m for world heights and fog.

#include <functional>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/aerial_perspective_pass.hpp"
#include "engine/renderer/atmosphere_settings.hpp"

namespace engine::renderer::atmosphere_ref {

struct Medium {
    glm::vec3 rayleigh_scatter{0.0F};
    float     mie_scatter = 0.0F;
    glm::vec3 extinction{0.0F};
};

[[nodiscard]] Medium sample_medium(const AtmosphereMediumGpu& a, float h_km);
[[nodiscard]] float  rayleigh_phase(float cos_theta);
[[nodiscard]] float  mie_phase(float cos_theta, float g); // Cornette-Shanks
[[nodiscard]] float  hg_phase(float cos_theta, float g);  // Henyey-Greenstein
[[nodiscard]] bool   intersects_ground(float r, float mu);
[[nodiscard]] float  distance_to_top(float r, float mu);

// exp(-optical depth) from radius r along zenith cosine mu to the top of the
// atmosphere, by midpoint quadrature with `steps` samples.
[[nodiscard]] glm::vec3 transmittance_to_top(const AtmosphereMediumGpu& a, float r, float mu,
                                             int steps = 512);

// Exact optical depth of the exponential height fog (x extinction /m at the
// base, y falloff /m, z base height m) along y(t) = y0 + dir_y t, t in [t0, t1] m.
[[nodiscard]] float height_fog_optical_depth(const glm::vec4& height_fog, float y0, float dir_y,
                                             float t0, float t1);

// World height (m) of the point t (m) along a ray from a camera at world
// height `camera_y` and radius `camera_r_km` with zenith cosine `mu`, on the
// curved planet (lib/fog.slang fog_curved_height; #222).
[[nodiscard]] double fog_curved_height(double camera_y, double camera_r_km, double mu, double t);

// The height fog's optical depth over [t0, t1] (m) of that ray, by
// quadrature of the density at the curved height (`steps` midpoint steps):
// the independent reference for the shaders' piecewise closed form.
[[nodiscard]] double height_fog_depth_curved(const glm::vec4& height_fog, double camera_y,
                                             double camera_r_km, double mu, double t0, double t1,
                                             int steps);

// LUT parameterisations (lib/atmosphere.slang), for sampling read-back LUTs.
[[nodiscard]] glm::vec2 transmittance_uv(float r, float mu);
[[nodiscard]] glm::vec2 multiscatter_uv(float r, float mu_sun);

// Slice depth (km) at normalised coordinate w (lib/aerial_perspective.slang).
[[nodiscard]] float ap_depth_km(float w);

// World-space view direction through screen uv of a clip -> world matrix,
// as atmos_aerial.slang's view_ray.
[[nodiscard]] glm::vec3 ap_view_ray(const glm::mat4& inv_view_proj, glm::vec2 uv);

// The light arriving at a point: transmittance toward a light from radius r
// at zenith cosine mu (to the top; 0 behind the planet is applied by the
// integrator), the multiple-scattering term at (r, mu), and (optional, 0
// when empty) the sky irradiance on the ground for a light at zenith cosine
// mu (R22.2.1's sky irradiance LUT).
struct LightField {
    std::function<glm::vec3(float r, float mu)> transmittance;
    std::function<glm::vec3(float r, float mu)> multiscatter;
    std::function<glm::vec3(float mu)>          sky_irradiance;
};

// The analytic light field: transmittance by quadrature through `a`, no
// multiple scattering.
[[nodiscard]] LightField analytic_light_field(const AtmosphereMediumGpu& a);

struct ApValue {
    glm::vec3 luminance{0.0F};     // in-scattered, per unit extra-atmospheric irradiance
    glm::vec3 transmittance{1.0F};
};

// Integrates `frame`'s air and height fog along `dir` (the fog's ambient is
// frame.fog_ambient's flat term: no IBL cube) and returns the value
// at each slice's depth (aerial_perspective_slices entries), with `substeps`
// midpoint steps per slice (the GPU uses 2).
[[nodiscard]] std::vector<ApValue> integrate_column(const ApFrameGpu& frame, const glm::vec3& dir,
                                                    const LightField& light, int substeps);

// One sky-view LUT texel (atmos_skyview.slang): the luminance per unit sun
// irradiance seen from radius `r` along `dir` (planet frame, y up) to the
// top of the atmosphere or to the ground, single scattering with the real
// phase functions plus the multiple-scattering term, each sample seeing the
// sun at its own zenith; ground rays add the medium's ground albedo lit by
// the transmitted sun and the sky irradiance at the sun's zenith where the
// ray lands, per unit sun irradiance, before the LUT's storage scale.
// `steps` midpoint steps (the LUT uses 32).
[[nodiscard]] glm::vec3 integrate_sky_ray(const AtmosphereMediumGpu& a, float r, const glm::vec3& dir,
                                          const glm::vec3& sun_to, const LightField& light,
                                          int steps);

} // namespace engine::renderer::atmosphere_ref
