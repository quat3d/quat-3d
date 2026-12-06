#pragma once

// Foliage wind bending (ROADMAP R14.2) — the CPU reference of
// assets/shaders/lib/foliage_wind.slang.
//
// Trees, bushes and grass-like meshes bend in the global wind field (R13.1,
// engine/weather/wind_field.hpp) as procedural vertex offsets, after Sousa,
// "Vegetation Procedural Animation and Shading in Crysis" (GPU Gems 3,
// ch. 16, 2007): a *main* bend of the whole plant along the wind, then
// *detail* bending of branches and leaf edges by smoothed triangle waves.
//
//   main bend    the stem bends like a cantilever under a uniform load
//                (Euler–Bernoulli: deflection shape w(x) = x^2 (6 - 4x + x^2) / 3
//                over the height fraction x, 1 at the tip). The tip deflects
//                by a fraction of the height that grows with aerodynamic drag
//                (speed^2), softly saturated, and sways around that mean at
//                the plant's natural frequency, along and (less) across the
//                wind (Zioma, "GPU-Generated Procedural Wind Animations for
//                Trees", GPU Gems 3, ch. 6). Each vertex keeps its distance
//                from the root (Sousa's length preservation), so a bending
//                tree does not stretch.
//   detail       branches bob up and down and along the wind, stiff near the
//                trunk and the ground; leaf edges flutter up and down. Two
//                smoothed triangle waves per motion at incommensurate rates
//                (Sousa's 1.975 / 0.793 and 0.375 / 0.193), phased by the
//                plant (a hash of its root) and by position, so neighbouring
//                leaves and branches move out of step. Sousa reads the
//                branch phase and stiffness from vertex colours; here they
//                are continuous functions of the position in the plant's
//                frame (the offset from its root in model units), so there is
//                no authoring pass, no tearing between neighbouring vertices,
//                and every part of a plant moves in step whatever its local
//                transform.
//
// Amplitudes scale with the wind at the plant's root (the R13.1 field at the
// reference height, scaled to two thirds of the plant's height with the log
// wind profile): detail motion with speed, the main bend with speed^2. The
// frequencies stay constant: a stateless shader cannot integrate a phase, and
// a frequency that followed the wind would jump the phase whenever it changed.
// Normals are not bent (the angles are small, as in Sousa).
//
// The offset is applied identically by every pass that rasterises the
// geometry (GBuffer, sun shadow casters, pick), and the velocity target
// evaluates it again with last frame's transform, wind and time, so TAA sees
// the motion. LOD levels of one mesh share its wind shape, so the halves of a
// crossfade bend together. A per-frame compute pass (FoliageWindPass)
// evaluates the field at every bending instance's root for this frame and the
// last into InstanceWind records; the vertex shaders read those by device
// address.

#include <cstdint>

#include <glm/glm.hpp>

#include "engine/asset/mesh_types.hpp"

namespace engine::renderer {

// Wind speed at which the authored amplitudes apply (m/s at the reference
// height; a "fresh breeze", Beaufort 5).
inline constexpr float k_foliage_wind_reference_speed = 10.0F;
// Cap on the tip deflection, as a fraction of the plant's height.
inline constexpr float k_foliage_max_deflection = 0.5F;
// Cap on speed / reference speed for the detail amplitudes (a storm flutters
// at most this many times the authored amplitude).
inline constexpr float k_foliage_max_wind_factor = 3.0F;
// The wind time is wrapped to this period (seconds) on the CPU so the phases
// keep float precision however long the wind has blown.
inline constexpr double k_foliage_wind_period_s = 4096.0;

// The draw index a pass pushes for a draw that does not bend (mirrors
// FOLIAGE_WIND_NONE in lib/foliage_wind.slang).
inline constexpr std::uint32_t foliage_wind_none = 0xFFFFFFFFU;

// How a model moves in the wind, as authored (the glTF material extras
// `quat_foliage.wind` block, material_foliage.hpp, and per-entity scales).
struct FoliageWindSettings {
    float bend = 0.0F;         // tip deflection / height at the reference speed
    float branch = 0.0F;       // branch bob amplitude (m) at the reference speed
    float sway = 0.0F;         // sway amplitude as a fraction of the mean bend
    float frequency_hz = 0.4F; // natural (sway) frequency
    float flutter = 0.0F;      // leaf-edge flutter amplitude (m) at the reference speed
    float flutter_hz = 1.5F;   // base rate of the detail waves

    [[nodiscard]] bool moves() const { return bend > 0.0F || branch > 0.0F || flutter > 0.0F; }
};

// The render settings' foliage group (render_settings.hpp `foliage.*`): wind
// on or off and global scales on the authored amplitudes, applied when the
// frame builds its draw records.
//
// Detail motion (branch bob and leaf flutter) ships off: its phases vary per
// vertex, so the corners of one leaf or needle card move out of step and the
// card shears (#584: per-card pivots and phases baked at cook time, flutter
// as a rotation). The materials keep their authored amplitudes; a scene or
// `render.settings` turns detail on with detail_scale > 0.
struct FoliageWindTuning {
    bool  enabled = true;
    float bend_scale = 1.0F;   // main bend and sway
    float detail_scale = 0.0F; // branch and leaf flutter (off until #584)

    static constexpr float k_max_scale = 4.0F;
};

// `settings` with `tuning`'s scales (all zero when tuning is off) and an
// entity's `scale` (InstancedMesh::wind_scale) on its amplitudes.
[[nodiscard]] FoliageWindSettings tuned(const FoliageWindSettings& settings,
                                        const FoliageWindTuning& tuning, float scale = 1.0F);

// One draw's wind shape, mirrors FoliageWindDraw in lib/foliage_wind.slang
// (64 bytes). Positions and lengths are in the draw's object space; the
// model matrix of each instance carries them to the world. For an
// InstancedMesh part, `root` and `up` are the placement's origin and up axis
// seen from the part's frame (the inverse of the part's local transform), so
// every part of one plant bends about the same root.
struct FoliageWindDraw {
    glm::vec4 root{0.0F};                  // xyz root, w = height above it
    glm::vec4 up{0.0F, 1.0F, 0.0F, 0.0F};  // xyz up (one height unit), w = crown radius
    glm::vec4 bend{0.0F};    // x bend, y sway, z sway frequency (Hz), w branch amplitude
    glm::vec4 flutter{0.0F}; // x leaf flutter amplitude, y wave rate (Hz), zw unused

    [[nodiscard]] bool moves() const {
        return root.w > 0.0F && (bend.x > 0.0F || bend.w > 0.0F || flutter.x > 0.0F);
    }
    bool operator==(const FoliageWindDraw&) const = default;
};
static_assert(sizeof(FoliageWindDraw) == 64, "must match lib/foliage_wind.slang FoliageWindDraw");

// The draw record for a plant of `height` with `crown_radius`, rooted at
// `root` with `up` (object space, `up` one height unit long), moving as
// `settings` (amplitudes in object units).
[[nodiscard]] FoliageWindDraw make_foliage_wind_draw(const FoliageWindSettings& settings,
                                                     glm::vec3 root, glm::vec3 up, float height,
                                                     float crown_radius);

// The record of one part of a model: the model's root is its frame's origin,
// up its +Y, `model_box` its extent in that frame (the height above the root
// is model_box.max.y, the crown radius the largest horizontal extent), and
// the part sits at `local` in that frame. No motion when the box has no
// height above the root.
[[nodiscard]] FoliageWindDraw make_foliage_wind_part(const FoliageWindSettings& settings,
                                                     const asset::Aabb& model_box,
                                                     const glm::mat4& local);

// `bounds` (a part's mesh bounds, object space) grown to hold every position
// `draw` can move it to (culling).
[[nodiscard]] asset::Aabb foliage_wind_bounds(const asset::Aabb& bounds,
                                              const FoliageWindDraw& draw);

// The wind at an instance's root for one frame, mirrors the halves of
// InstanceWind in lib/foliage_wind.slang: xy = horizontal velocity (world X,
// Z; m/s at the reference height), z = gust multiplier, w = wrapped wind
// time (s).
using InstanceWindSample = glm::vec4;

// Both frames of one instance (32 bytes), written by FoliageWindPass.
struct InstanceWind {
    InstanceWindSample current{0.0F};
    InstanceWindSample previous{0.0F};
};
static_assert(sizeof(InstanceWind) == 32, "must match lib/foliage_wind.slang InstanceWind");

// The plant's phase (cycles) from its root's world position: continuous, so
// the parts of one plant, which reach its root through different transform
// chains, agree to the last bits (a hash of cells would split them where a
// root sits on a cell border, as scene positions on whole metres do).
[[nodiscard]] float foliage_instance_phase(glm::vec3 root_world);

// Sousa's smoothed triangle wave in [-1, 1] (period 1).
[[nodiscard]] float foliage_smooth_wave(float x);

// The cantilever deflection shape at height fraction x in [0, 1] (0 at the
// root, 1 at the tip, zero slope at the root).
[[nodiscard]] float foliage_bend_shape(float x);

// The world-space position of `object_pos` of an instance with `model`,
// moved by the wind `wind` as `draw` describes. Without motion (draw.moves()
// false) it is model * object_pos.
[[nodiscard]] glm::vec3 foliage_wind_position(const FoliageWindDraw& draw, const glm::mat4& model,
                                              glm::vec3 object_pos, const InstanceWindSample& wind);

// An upper bound on how far `draw` moves any vertex (object units): the
// padding culling bounds need.
[[nodiscard]] float foliage_wind_reach(const FoliageWindDraw& draw);

} // namespace engine::renderer
