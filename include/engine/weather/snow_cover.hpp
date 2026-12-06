#pragma once

// Snow cover as a material layer (ROADMAP R13.2, #669, #311): graphics-free
// references of what assets/shaders/lib/weather_surface.slang's SnowLayer
// does on the GPU, so the tests can pin its behaviour.
//
// The coverage mask is the product of three things: the surface's slope (its
// normal facing up: steeper faces hold snow as the cover deepens),
// the snow bed (occlusion from above, from the rain-occlusion map, Tatarchuk
// 2006: a face buried below the snowpack's surface shows the snow, a point
// under a roof stays bare) and noise that breaks the edge. The bed's
// comparison is filtered over the map's texels with the bilinear tent of
// shadow-map PCF (Castano, "Shadow Mapping Summary", 2013; GPU Gems ch. 11),
// so the edge of a bare patch ramps over about three texels instead of
// stepping at every texel boundary (#311).
//
// Snow's diffuse lobe is a wrap diffuse (Green, "Real-Time Approximations to
// Subsurface Scattering", GPU Gems ch. 16, 2004): light scattered inside the
// snowpack reaches past the terminator, which softens the shading. It is
// normalised here so that its integral over the sphere equals Lambert's
// (energy conserving, McAuley, "Energy-Conserving Wrapped Diffuse", 2011),
// see wrap_diffuse.

#include <span>

#include <glm/glm.hpp>

namespace engine::weather {

// Width of the slope ramp, as a normal's y (the same as the terrain's snow).
inline constexpr float k_snow_slope_ramp = 0.12F;
// Depth of lying snow at full accumulation (m): a deep snowpack.
inline constexpr float k_snow_depth_m = 0.3F;
// The wrap-diffuse width of snow: how far past the terminator light reaches.
inline constexpr float k_snow_wrap = 0.35F;
// The share of a full window of buried texels from which a point counts as
// fully buried: the tent average saturates there, so a kerb's foot (where a
// few texels are not buried) shows no thin line of the covered material.
inline constexpr float k_snow_burial_full = 0.8F;
// Reflectance of snow (mean of the RGB albedo): high, but never 1.
inline constexpr glm::vec3 k_snow_albedo{0.83F, 0.86F, 0.90F};

[[nodiscard]] float smooth_step(float edge0, float edge1, float x);

// The up-facing threshold on a geometric normal's y for a cover (0..1): it
// falls as snow deepens, so steeper faces hold snow.
[[nodiscard]] float snow_slope_threshold(float cover);
// How settled the cover is (0 for a dusting, 1 from a third of full).
[[nodiscard]] float snow_settle(float cover);

// Coverage of a point on open ground from its slope alone. `noise` is the
// edge noise in -0.4..0.4 (the shader's (n - 0.5) * 0.8). The ramp is a
// smoothstep, so the edge has a thickness profile (thin at its outer rim)
// instead of a linear wedge.
[[nodiscard]] float snow_slope_cover(float normal_y, float cover, float noise);

// How buried one occlusion-map texel says a point is: its height above the
// bed it reads (m, along the fall direction: negative = the bed is above the
// point, i.e. under a roof). 1 within the snowpack's depth, 0 on a roof's
// underside and on tall tops.
[[nodiscard]] float snow_burial(float bed_height, float depth);

// The tent-filtered burial: `bed_height` are the 4x4 texels around the point
// (row-major), `frac` the point's sub-texel position (0..1). The weights are
// those of rain_exposure's PCF. Continuous in `frac`.
[[nodiscard]] float snow_burial_filtered(std::span<const float, 16> bed_height, glm::vec2 frac,
                                         float depth);

struct SnowCoverInput {
    float amount = 0.0F;            // accumulated snow, 0..1 (after the rain cover's exposure)
    float high = 0.0F;              // 0..1, how far above the descending snowline the point is
    float normal_y = 1.0F;
    float noise = 0.0F;             // -0.4..0.4
    float burial = 0.0F;            // snow_burial_filtered
    float open = 1.0F;              // share of the snowfall reaching the point (rain exposure)
};

// Final coverage 0..1 of the surface by snow: the slope mask, or the buried
// share (where the point shows the snow surface that lies flat on the bed),
// times the share of the snowfall reaching the point.
[[nodiscard]] float snow_coverage(const SnowCoverInput& in);

// Energy-conserving wrap diffuse: (n.l + w) / (1 + w)^2 on n.l >= -w. Its
// integral over the sphere is pi (Lambert's), whatever w.
[[nodiscard]] float wrap_diffuse(float n_dot_l, float wrap);

// ---- Sparkle -------------------------------------------------------------------------
// Sunlight glinting off ice facets (lib/weather_surface.slang's snow_sparkle).
// A lattice of k_snow_sparkle_cell_m cells in world space, each holding one
// facet whose normal is a pcg3d-hashed tilt of the surface normal (Jarzynski &
// Olano 2020, bit-identical to the shader's); a cell glints when its facet
// mirrors the light toward the eye. After the idea of Jakob et al.,
// "Discrete Stochastic Microfacet Models" (2014) and Zirr & Kaplanyan,
// "Real-time Rendering of Procedural Multiscale Materials" (I3D 2016).
inline constexpr float k_snow_sparkle_cell_m = 0.02F;
inline constexpr float k_snow_sparkle_strength = 0.5F; // radiance factor of a full glint

// The unit facet normal of the lattice cell holding `world_pos`.
[[nodiscard]] glm::vec3 snow_sparkle_facet(const glm::vec3& world_pos, const glm::vec3& n);
// The radiance factor (times the light's) of the glint: 0 where a cell is
// smaller than a pixel (`pixel_m`, world size of a pixel there), 0 away from
// the mirror direction, at most k_snow_sparkle_strength. `v` and `l` point
// from the surface to the eye and to the light.
[[nodiscard]] float snow_sparkle(const glm::vec3& world_pos, const glm::vec3& n,
                                 const glm::vec3& v, const glm::vec3& l, float pixel_m);

// ---- Falling flakes (precipitation_draw.slang's vertex_particles) ---------------------
// A flake is drawn at 1.5..6 pixels (a dot, not a white disc next to the
// camera); coverage that the clamp removes moves into alpha. Its opacity
// fades in from 0.3 m to 1.5 m from the camera.
inline constexpr float k_flake_min_px = 1.5F;
inline constexpr float k_flake_max_px = 6.0F;
inline constexpr float k_flake_fade_near_m = 0.3F;
inline constexpr float k_flake_fade_far_m = 1.5F;
inline constexpr float k_flake_opacity = 0.9F;

// The drawn size (m) of a flake of true (scaled) size `size_m` where a pixel
// is `pixel_m` across.
[[nodiscard]] float flake_drawn_size(float size_m, float pixel_m);
// Its opacity at view distance `dist_m`, before the layer fade.
[[nodiscard]] float flake_alpha(float size_m, float pixel_m, float dist_m);

} // namespace engine::weather
