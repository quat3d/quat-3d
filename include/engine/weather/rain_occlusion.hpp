#pragma once

// The rain-occlusion map's geometry and the splash placement it seeds
// (ROADMAP R13.2) — graphics-free references of what the renderer does.
//
// Occlusion ("rain shadow") map: Tatarchuk, "Artist-directable real-time
// rain rendering in city environments" (SIGGRAPH 2006 course, the ATI Toy
// Shop demo) renders the scene's depth from above, along the direction the
// rain falls, into a map around the camera; anything deeper along that
// direction than the map's first surface is under cover. Particles respawn
// there, the wet / puddle layers fade out there, and splashes land on the
// map's first surface. The map here is an orthographic view along the mean
// fall direction (the wind slants it), centred on the camera and snapped to
// whole texels in its own plane so it does not swim as the camera moves.
// The direction is quantised (tilt in k_fall_tilt_step_deg steps, heading in
// k_fall_heading_step_deg steps, tilt at most k_fall_max_tilt_deg) so the
// map and the splash lattice stay put while the wind wavers.
//
// Splashes are stateless: a lattice of k_splash_cell_m cells in world XZ
// around the camera, one potential splash per cell per cycle of its
// lifetime. Each cell's phase, activation and jitter are hashes of its world
// cell coordinates and cycle number, and its surface is where the map's ray
// through the cell's point (at world height 0, projected along the fall
// direction) first hits geometry. Slots map to cells toroidally, so a cell
// keeps its splashes as the camera moves; nothing is simulated.

#include <cstdint>

#include <glm/glm.hpp>

namespace engine::weather {

inline constexpr float k_fall_max_tilt_deg = 40.0F;
inline constexpr float k_fall_tilt_step_deg = 2.5F;
inline constexpr float k_fall_heading_step_deg = 7.5F;

// The unit direction precipitation falls along for a mean horizontal wind
// (world XZ, m/s, at the particles' height) and fall speed: quantised and
// tilt-limited as above.
[[nodiscard]] glm::vec3 precipitation_fall_direction(glm::vec2 wind_xz, float fall_speed);

inline constexpr std::uint32_t k_rain_occlusion_resolution = 512;
inline constexpr float k_rain_occlusion_half_extent_m = 48.0F; // 96 m map, 19 cm texels
inline constexpr float k_rain_occlusion_above_m = 60.0F;  // top plane above the camera
inline constexpr float k_rain_occlusion_depth_m = 160.0F; // depth range along the fall

// The map's projection. Map coordinates: (u, v) in [0, 1]^2 across the map
// (texel row = v * resolution: Vulkan's viewport with clip y = 2 v - 1),
// depth in [0, 1] along the fall from the top plane.
struct RainOcclusionFrame {
    glm::vec3 origin{0.0F}; // centre of the top plane (world)
    glm::vec3 axis_u{1.0F, 0.0F, 0.0F};
    glm::vec3 axis_v{0.0F, 0.0F, 1.0F};
    glm::vec3 fall{0.0F, -1.0F, 0.0F};
    float     half_extent_m = k_rain_occlusion_half_extent_m;
    float     depth_m = k_rain_occlusion_depth_m;
    std::uint32_t resolution = k_rain_occlusion_resolution;

    [[nodiscard]] glm::vec3 to_map(const glm::vec3& world) const;
    [[nodiscard]] glm::vec3 from_map(const glm::vec3& map) const;
    // World -> clip (orthographic; clip z = map depth), glm column-major.
    [[nodiscard]] glm::mat4 view_proj() const;
    [[nodiscard]] float texel_m() const {
        return 2.0F * half_extent_m / static_cast<float>(resolution);
    }
};

// The frame for a camera: axes from `fall` (axis_v is horizontal), origin
// k_rain_occlusion_above_m above the camera along -fall, snapped to whole
// texels across the map and to whole metres along the fall.
[[nodiscard]] RainOcclusionFrame rain_occlusion_frame(const glm::vec3& camera,
                                                      const glm::vec3& fall);

// Depth bias (map depth units) below which a point still counts as exposed:
// half a texel plus 5 cm (~14 cm), so nothing shows under a thin roof.
// Receivers on slopes add their own normal offset (the lighting pass).
[[nodiscard]] float rain_occlusion_bias(const RainOcclusionFrame& frame);

// A point is under cover when it lies inside the map and deeper along the
// fall than the map's first surface (`map_depth` at its texel) by more than
// the bias. Outside the map nothing is under cover.
[[nodiscard]] bool rain_occluded(const RainOcclusionFrame& frame, const glm::vec3& world,
                                 float map_depth);

// ---- Splashes -------------------------------------------------------------

inline constexpr float         k_splash_cell_m = 0.5F;
inline constexpr std::uint32_t k_splash_grid = 96; // 48 m square around the view (near layer centre)
inline constexpr std::uint32_t k_splash_slots = k_splash_grid * k_splash_grid;
inline constexpr float k_rain_splash_life_s = 0.3F;
inline constexpr float k_snow_puff_life_s = 0.7F;

struct SplashParams {
    glm::vec2     focus_xz{0.0F}; // the lattice is centred here (the near layer's centre)
    float         cycles = 0.0F;  // simulated time / lifetime, wrapped (CPU)
    float         rate = 0.0F;    // chance a cell splashes in a cycle (0..1)
    std::uint32_t seed = 1;
};

// The first world cell of the lattice window (its lowest X / Z cell index).
[[nodiscard]] glm::ivec2 splash_base_cell(glm::vec2 focus_xz);

// The share of world cell `cell`'s splashes shown in the window starting at
// `base_cell`: 1 near the window's centre, falling with the distance from it
// (k_splash_fade_start .. k_splash_fade_end of the half width) to 0 before
// its boundary. Radial, so the splash field thins out with distance instead
// of ending at a square or a ring on the ground (#668); the shader thins the
// cells (the splash rate times the fade) rather than dimming them. Cells
// entering and leaving the window as it follows the camera do so at zero.
inline constexpr float k_splash_fade_start = 0.45F;
inline constexpr float k_splash_fade_end = 0.95F;
[[nodiscard]] float splash_window_fade(glm::ivec2 cell, glm::ivec2 base_cell);

// The world cell slot `slot` covers this frame (toroidal: every cell of the
// window is covered by exactly one slot, and a cell keeps its slot until it
// leaves the window).
[[nodiscard]] glm::ivec2 splash_cell(std::uint32_t slot, glm::ivec2 base_cell);

struct Splash {
    bool      active = false;
    float     age = 0.0F;       // 0..1 of the lifetime
    glm::vec2 point_xz{0.0F};   // world XZ of the lattice point (inside the cell)
    float     random = 0.0F;    // per splash variation (size, shape)
};

// The splash of world cell `cell` this cycle.
[[nodiscard]] Splash splash_of(glm::ivec2 cell, const SplashParams& params);

// Whether world cell `cell`'s splashes are snow puffs at a falling mix of
// `snow_share` (a hash of the cell alone, so a cell keeps its kind).
[[nodiscard]] bool splash_is_puff(glm::ivec2 cell, std::uint32_t seed, float snow_share);

// Where a splash at lattice point `point_xz` lands: the map coordinates of
// the ray through (x, 0, z) along the fall (the caller reads the depth there
// and reconstructs the surface with from_map).
[[nodiscard]] glm::vec2 splash_map_uv(const RainOcclusionFrame& frame, glm::vec2 point_xz);

} // namespace engine::weather
