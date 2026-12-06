#pragma once

// Precipitation (ROADMAP R13.2) — CPU side and references of what the GPU
// does: the rain / snow / sleet split, drop and flake microphysics, the
// camera-anchored particle volume and its per-particle step. The renderer's
// precipitation_sim.slang / lib/precipitation_common.slang evaluate the same
// functions on the GPU (keep the two in step; tests compare them).
//
// Particles live in a box around the camera (a precipitation "layer"). Their
// horizontal coordinates wrap around the box (a torus), so the box can follow
// the camera without spawning or killing anything: wrapping is a translation
// on the torus, which keeps a uniform distribution uniform — the density is
// the same whatever the camera does. A particle that falls out of the bottom
// of the box, or below the rain-occlusion map's surface (a roof, a tree, the
// ground: rain_occlusion.hpp), is respawned at the top of the box with a new
// random position, size and kind (its generation advances), so nothing ever
// falls under a roof.
//
// Models (cited where they are implemented, precipitation.cpp):
//   - rain / snow split near freezing: Dai (2008), GRL 35 L12802 (the land
//     fit of snow frequency against air temperature, as R25.1's climate);
//   - raindrop sizes: Marshall & Palmer (1948), J. Meteor. 5, 165-166;
//   - raindrop fall speed: Atlas, Srivastava & Sekhon (1973), Rev. Geophys.
//     11(1), the fit to Gunn & Kinzer (1949);
//   - snowflake sizes: Sekhon & Srivastava (1970), J. Atmos. Sci. 27
//     (melted-equivalent diameters, widened to flake sizes after Magono &
//     Nakamura 1965);
//   - snowflake fall speed: Locatelli & Hobbs (1974), J. Geophys. Res. 79,
//     the dry-aggregate fit v = 0.8 D^0.16 (m/s, D in mm); wet (sleet)
//     flakes fall up to 2.5x faster.

#include <cstdint>
#include <functional>

#include <glm/glm.hpp>

#include "engine/weather/weather_state.hpp"

namespace engine::weather {

// ---- What falls ----------------------------------------------------------

// Dai (2008): the fraction of precipitation falling as snow at air
// temperature `t_c` (normalised fit: 0.5 at +1.17 C, > 0.95 below -2 C,
// < 0.02 above +6 C).
[[nodiscard]] float snow_frequency(float t_c);

// How mixed the phase is at `t_c`: 4 f (1 - f) with f = snow_frequency, 1 at
// the 50 % point, ~0 far from freezing.
[[nodiscard]] float sleet_mixing(float t_c);

// The share of falling particles that are snow (0 = rain .. 1 = snow; in
// between is sleet): the weather's type decides, and near freezing the other
// phase mixes in — up to half at the 50 % temperature. A type far from its
// natural temperature (snow at +12 C) still falls as that type: the type is
// authoritative, the temperature only adds sleet where the phases coexist.
[[nodiscard]] float snow_share(PrecipitationType type, float t_c);

// ---- Microphysics ----------------------------------------------------------

// Rain rate (mm/h) and snowfall rate (mm/h water equivalent) at intensity
// 0..1: quadratic, so 0.2 is light (2 / 0.4 mm/h) and 1 a downpour (50 mm/h)
// or a heavy snowfall (10 mm/h).
[[nodiscard]] float rain_rate_mm_h(float intensity);
[[nodiscard]] float snow_rate_mm_h(float intensity);

// Exponential size distributions N(D) = N0 exp(-lambda D): the slope
// (1 / mm) for a rain rate (Marshall & Palmer) and a snowfall rate (Sekhon &
// Srivastava). Rates below 0.1 mm/h are taken as 0.1.
[[nodiscard]] float marshall_palmer_lambda(float rain_rate);
[[nodiscard]] float snow_size_lambda(float snow_rate);

// The diameter (mm) at quantile `u` in [0, 1) of an exponential
// distribution with slope `lambda`, truncated to [min_mm, max_mm] (inverse
// CDF of the truncated distribution, so every u maps inside the range).
[[nodiscard]] float sample_diameter(float lambda, float u, float min_mm, float max_mm);

inline constexpr float k_drop_min_mm = 0.5F; // smaller drops are invisible as streaks
inline constexpr float k_drop_max_mm = 6.0F; // larger ones break up
inline constexpr float k_flake_min_mm = 1.0F;
inline constexpr float k_flake_max_mm = 14.0F;
// Sekhon & Srivastava's sizes are melted-equivalent diameters; a dry
// aggregate is about four times wider than the drop it melts into
// (Magono & Nakamura 1965; Locatelli & Hobbs' speeds use the flake's own size).
inline constexpr float k_flake_per_melted = 4.0F;

// Terminal fall speeds (m/s) by diameter (mm): Atlas et al. (1973) for drops
// (9.65 - 10.3 exp(-0.6 D), floored at 0.3 m/s); dry snow aggregates
// 0.8 D^0.16, faster when wet: `melt` in [0, 1] (sleet_mixing) scales it up
// to 2.5x.
[[nodiscard]] float drop_terminal_velocity(float diameter_mm);
[[nodiscard]] float flake_terminal_velocity(float diameter_mm, float melt);

// The fall speed of the particle of median volume diameter (D0 = 3.67 /
// lambda) at an intensity / mix, for the rain-occlusion map's direction.
[[nodiscard]] float mean_fall_speed(float intensity, float snow_share, float melt);

// ---- The particle volume -----------------------------------------------------

// One nested box of particles around the camera. The near layer is dense and
// drawn in detail; the mid layer is sparser, its particles larger and
// longer, and hidden inside the near box (each pixel's precipitation comes
// from one layer). Beyond the mid box the far layer (screen-space sheets and
// haze) takes over.
struct PrecipitationLayer {
    glm::vec3     half_extents{1.0F};
    std::uint32_t capacity = 0;   // particles at full intensity
    float         size_scale = 1.0F; // drawn width multiplier (LOD)
};
inline constexpr PrecipitationLayer k_near_layer{{14.0F, 9.0F, 14.0F}, 32768U, 1.0F};
inline constexpr PrecipitationLayer k_mid_layer{{44.0F, 20.0F, 44.0F}, 24576U, 1.8F};
inline constexpr std::uint32_t k_precipitation_layers = 2;
inline constexpr std::uint32_t k_precipitation_capacity =
    k_near_layer.capacity + k_mid_layer.capacity;

// Particles of `layer` that fall at `intensity` (0..1, already scaled by the
// settings): linear in intensity, at least none, at most the capacity.
[[nodiscard]] std::uint32_t active_particles(const PrecipitationLayer& layer, float intensity);

// How far ahead of the camera a layer box's centre sits, as a share of its
// half width.
inline constexpr float k_layer_ahead = 1.0F / 3.0F;

// The layer box's centre for a camera: ahead of it along its horizontal
// view direction by k_layer_ahead of its half width (more of the box is in
// view), at the camera's height. `forward` need not be horizontal or unit.
[[nodiscard]] glm::vec3 layer_centre(const PrecipitationLayer& layer, const glm::vec3& camera,
                                     const glm::vec3& forward);

// Each layer's particles fill its box (the toroidal wrap), but are drawn
// only inside the box's inscribed cylinder, fading out radially: a square
// box's edge, or any edge at all, would show as a line where the streaks
// stop (#668). The volume is camera-relative rain after Tatarchuk, "Artist-
// Directable Real-Time Rain Rendering in City Environments" (ToyShop, SIGGRAPH
// 2006 course): nested particle volumes that fade out well before their
// boundary, with distant rain drawn as layered sheets and haze instead.
//
// A layer volume's normalised cylindrical distance: the horizontal distance
// from the box's vertical axis over its half width, or the height off its
// centre over its half height, whichever is larger (0 at the centre, 1 on
// the inscribed cylinder). Layer boxes are square in plan (half x == half z).
[[nodiscard]] float layer_edge(const glm::vec3& p, const glm::vec3& centre, const glm::vec3& half);

// The band of layer_edge() over which a layer fades out: opaque inside
// k_layer_fade_start, gone at k_layer_fade_end (well inside the volume).
inline constexpr float k_layer_fade_start = 0.7F;
inline constexpr float k_layer_fade_end = 0.95F;

// A particle's draw opacity from the layer volumes (mirrored by
// precipitation_draw.slang): the near layer (0) fades out over its fade band;
// the mid layer (1) fades in over exactly that band, so the two sum to 1
// across the hand-over and the mid layer's larger drops never show inside
// the near volume, and fades out over its own fade band. Both reach 0 before
// their volume's edge.
[[nodiscard]] float particle_layer_fade(std::uint32_t layer, const glm::vec3& p,
                                        const glm::vec3& near_centre, const glm::vec3& near_half,
                                        const glm::vec3& mid_centre, const glm::vec3& mid_half);

// How much of the near layer's look a layer gives per metre of view: its
// particle density times its drawn width, relative to the near layer's. The
// mid layer is far sparser (about 6 %): where the near layer fades out, the
// far sheets make up the rest (far_sheet_weight).
[[nodiscard]] constexpr float layer_coverage(const PrecipitationLayer& layer) {
    const auto density = [](const PrecipitationLayer& l) {
        return static_cast<float>(l.capacity) /
               (l.half_extents.x * l.half_extents.y * l.half_extents.z) * l.size_scale;
    };
    return density(layer) / density(k_near_layer);
}

// The far layer's sheets stand for the rain the particles do not draw: a
// sheet point's weight is what the particle layers leave of the near layer's
// coverage there, 1 - near fade - mid coverage x mid fade, clamped to
// 0..1. It is 0 inside the near volume and rises continuously through the
// hand-over, so the drawn rain neither stops nor doubles at any distance.
[[nodiscard]] float far_sheet_weight(const glm::vec3& q, const glm::vec3& near_centre,
                                     const glm::vec3& near_half, const glm::vec3& mid_centre,
                                     const glm::vec3& mid_half, float mid_coverage);

// Optical depth of the far layer's haze along a view ray to distance `d`
// (m): extinction x the integral of smoothstep(start, end, s) over 0..d. The
// haze is the rain beyond the particles, so it ramps in over the near
// layer's fade instead of starting at a radius: a kink there would draw a
// ring on flat ground (a Mach band). Continuous with a continuous slope.
[[nodiscard]] float haze_optical_depth(float d, float extinction, float start, float end);

// The haze ramp's start and end distances from the camera (m): the nearest
// and farthest the near layer's fade band reaches (its centre sits ahead of
// the camera, layer_centre).
[[nodiscard]] glm::vec2 haze_ramp(const PrecipitationLayer& near_layer);

// Camera speeds the streaks follow (m/s); a faster move is a cut.
inline constexpr float k_streak_max_camera_speed_mps = 60.0F;

// The camera velocity the streaks are stretched by (their motion relative
// to the camera over the exposure): (current - previous) / dt, clamped to
// k_streak_max_camera_speed_mps, and zero without a previous position, for
// dt <= 0, and on a cut (a move faster than twice that speed, or one that
// leaves the near box's half width), so a teleport or a cinematic cut never
// stretches every drop across the screen.
[[nodiscard]] glm::vec3 streak_camera_velocity(const glm::vec3* previous, const glm::vec3& current,
                                               float dt);

// `p` wrapped into the box (centre, half): x and z modulo the box's width,
// y modulo its height (an updraft above the top re-enters at the bottom).
[[nodiscard]] glm::vec3 wrap_into_volume(const glm::vec3& p, const glm::vec3& centre,
                                         const glm::vec3& half);

// ---- Per-particle state and step (mirrored by precipitation_sim.slang) -------

// One particle (std430, 32 bytes). `state`: bit 0 = snow flake (else a drop),
// bits 1.. = generation (advances at each respawn).
struct PrecipitationParticle {
    glm::vec3     position{0.0F};
    std::uint32_t state = 0;
    glm::vec3     velocity{0.0F};
    float         diameter_mm = 1.0F;
};
static_assert(sizeof(PrecipitationParticle) == 32, "must match lib/precipitation_common.slang");

[[nodiscard]] inline bool is_flake(const PrecipitationParticle& p) { return (p.state & 1U) != 0; }
[[nodiscard]] inline std::uint32_t generation(const PrecipitationParticle& p) { return p.state >> 1U; }

// The step's inputs for one layer (the GPU gets the same numbers).
struct PrecipitationStepParams {
    glm::vec3     centre{0.0F};
    glm::vec3     half_extents{1.0F};
    std::uint32_t seed = 1;          // layer seed (hash input)
    float         dt = 0.0F;
    float         time_s = 0.0F;     // wrapped simulated time (snow flutter phase)
    float         snow_share = 0.0F; // 0 rain .. 1 snow
    float         melt = 0.0F;       // sleet_mixing: wet flakes fall faster
    float         rain_lambda = 2.0F; // marshall_palmer_lambda
    float         snow_lambda = 1.0F; // snow_size_lambda
    float         wind_factor = 1.0F; // the 10 m wind scaled to particle height
    float         flutter = 0.0F;    // snow flutter amplitude m/s (turbulence)
};

// Particle `index`'s random number of stream `stream` in [0, 1) for its
// generation (PCG hash; the shader's particle_random01 with the generation
// folded into the seed).
[[nodiscard]] float precipitation_random01(std::uint32_t seed, std::uint32_t index,
                                           std::uint32_t generation, std::uint32_t stream);

// The particle `index` respawned with generation `gen` at the top of the box
// (a fresh position, kind, size and its terminal velocity). `initial`:
// anywhere in the box's height (filling an empty volume), else in the top
// slice it would have fallen through this step.
[[nodiscard]] PrecipitationParticle respawn_particle(const PrecipitationStepParams& params,
                                                     std::uint32_t index, std::uint32_t gen,
                                                     bool initial);

// Terminal fall speed of a particle (its kind and size).
[[nodiscard]] float particle_fall_speed(const PrecipitationParticle& p, float melt);

// One step: the velocity relaxes toward the local wind (`wind`, m/s at the
// reference height, scaled by wind_factor) plus the terminal fall, with the
// particle's aerodynamic response time v_t / g (drops respond in ~0.7 s,
// flakes in ~0.1 s; exact exponential, frame-rate independent), flakes
// flutter; then the position advances and wraps into the box. A particle
// below the bottom of the box (after the box, which follows the camera, has
// re-filed it), or where `occluded(position)` says it is
// under cover, respawns (respawn_particle, next generation).
using OcclusionTest = std::function<bool(const glm::vec3&)>;
void precipitation_step(PrecipitationParticle& p, std::uint32_t index,
                        const PrecipitationStepParams& params, const glm::vec3& wind,
                        const OcclusionTest& occluded);

} // namespace engine::weather
