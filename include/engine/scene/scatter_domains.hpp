#pragma once

// Scatter domains beyond rect / circle (ROADMAP R9.5; design:
// docs/design/cozy-builder.md §4.5, user guide: docs/scatter.md).
//
//   curve    candidates along G18 splines or a curve network: 1D spacing
//            (regular with jitter, or 1D Poisson), bands across the curve,
//            tangent / frame alignment, start / end margins, and spline
//            `tags` that skip placement (gates).
//   surface  area-weighted triangle sampling of a mesh (a primitive shape, or
//            a mesh a ScatterSources resolver supplies: R23.2's DynamicMesh
//            store) with a normal filter.
//   masks    inclusion / exclusion by distance to curves, polygons, boxes and
//            spheres, and by terrain paint channels (G19).
//   brush    a ScatterBrush: an ordered list of seeded add / erase strokes;
//            replaying the list reproduces the layer, so undo pops a stroke.
//
// This header holds the plain data (embedded in the components) and the pure
// placement functions, which work in world space and know nothing of the
// ECS; scatter.hpp's scatter_system gathers their inputs from the registry.
//
// Determinism: everything here is bit-identical on every platform (a brush
// over an R9.2 rect / circle scatter erases by position bits that come from
// libm there, so that combination is per-platform only). It uses
// only + - * / and sqrt (correctly rounded under IEEE 754), integer hashing,
// and its own polynomial sine / cosine (turn_sincos) instead of libm, and is
// compiled without floating-point contraction (src/scene/CMakeLists.txt), as
// engine_spline is. tests/scene/scatter_determinism_test.cpp pins the bits.
// Each candidate's randomness comes from a hash of (seed, source, band,
// index), so one candidate's fate never depends on another's samples (bar
// minimum-spacing rejection, which runs in generation order).

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "engine/spline/curve.hpp"

namespace engine::scene {

// ---------------------------------------------------------------------------
// Ground and other world inputs
// ---------------------------------------------------------------------------

struct GroundSample {
    float     height = 0.0F; // world Y, metres
    glm::vec3 normal{0.0F, 1.0F, 0.0F};
};

// Terrain paint channels a mask can read (G19.1 `PaintChannel`, same order).
inline constexpr std::uint32_t k_scatter_paint_channels = 4; // dirt, gravel, soil, grass

// Where scatters put things. `sample` returns the ground at world (x, z), or
// nullopt where no ground is known (an unloaded streamed tile: the candidate
// is skipped). An empty `sample` means "no terrain": flat ground at the
// scatter entity's own height. `revision` returns a value that changes
// whenever the ground inside the world XZ rectangle [min, max] changes (a
// tile loads, unloads or regenerates, or a terrain edit lands); empty means
// the ground never changes. `paint` returns a paint channel's weight in
// [0, 1] at world (x, z) (G19 terrain paint; empty or nullopt: unpainted, 0).
struct ScatterGround {
    std::function<std::optional<GroundSample>(float x, float z)>       sample;
    std::function<std::uint64_t(glm::vec2 min_xz, glm::vec2 max_xz)> revision;
    std::function<std::optional<float>(std::uint32_t channel, float x, float z)> paint;
};

// A triangle mesh to scatter on, in its owner's local frame.
struct SurfaceMesh {
    std::vector<glm::vec3>     positions{};
    std::vector<std::uint32_t> indices{}; // triangle list
    std::uint64_t              revision = 0; // changes whenever the geometry does
};

// Resolves ScatterSurface::mesh ids that are not built-in primitives
// ("primitive:<shape>"), e.g. to R23.2's DynamicMeshStore. nullptr: unknown
// (yet); the scatter regenerates once the revision changes.
using SurfaceMeshResolver = std::function<std::shared_ptr<const SurfaceMesh>(std::string_view id)>;

// ---------------------------------------------------------------------------
// Placement style (the R9.2 fields every domain shares)
// ---------------------------------------------------------------------------

struct ScatterStyle {
    glm::vec2 scale_range{0.8F, 1.2F};
    bool      random_yaw = true;
    float     align_to_normal = 0.0F; // 0 upright .. 1 along the ground / surface normal
    float     base_offset = 0.0F;     // lift along the placement's up, x scale
    float     mirror = 0.0F;          // fraction mirrored (negative X scale)
    glm::vec2 slope_deg{0.0F, 90.0F}; // keep ground slopes in [x, y]
    glm::vec2 height_m{-1.0e4F, 1.0e4F};
};

// One placement in world space. The instance matrix is
// T(position) * R(rotation) * S(scale, with X negated when mirrored).
struct ScatterPlacement {
    glm::vec3 position{0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    float     scale = 1.0F;
    bool      mirrored = false;
    bool operator==(const ScatterPlacement&) const = default;
};

// ---------------------------------------------------------------------------
// Curve domain
// ---------------------------------------------------------------------------

// Which splines a curve domain or mask reads. network != 0: every spline in
// that G18.2 curve network (only the one whose Spline::id is `spline` when
// that is non-zero), split at the network's nodes. network == 0 and
// spline != 0: the spline(s) with that Spline::id. Both 0: the scatter
// entity's own Spline.
struct ScatterCurveRef {
    std::uint32_t network = 0;
    std::uint32_t spline = 0;
    bool operator==(const ScatterCurveRef&) const = default;
};

enum class ScatterCurvePattern : std::uint8_t {
    regular, // every `spacing`, each moved by up to +-jitter/2 spacings
    poisson, // 1D Poisson: gaps uniform in [min_spacing, 2 spacing - min_spacing]
};

enum class ScatterAlign : std::uint8_t {
    up,      // upright; random yaw when random_yaw (R9.2 behaviour)
    tangent, // +X along the curve (projected on XZ), +Y up: fence posts
    frame,   // the curve's rotation-minimising frame (+X tangent, +Y its up)
};

// A row of placements across the curve. `across` is the offset range along
// the frame's right vector (each placement draws uniformly in it): metres, or
// fractions of the curve's half width when `relative` (-1 = left edge, 1 =
// right edge). spacing_scale multiplies the domain's spacing; `phase` shifts
// this band's first placement (metres), e.g. half a spacing to stagger rows.
struct ScatterBand {
    glm::vec2 across{0.0F, 0.0F};
    bool      relative = false;
    float     spacing_scale = 1.0F;
    float     phase = 0.0F;
    bool operator==(const ScatterBand&) const = default;
};

inline constexpr std::size_t k_scatter_max_bands = 16;

struct ScatterCurve {
    ScatterCurveRef     source{};
    ScatterCurvePattern pattern = ScatterCurvePattern::regular;
    float               spacing = 2.0F;     // metres between placements along the curve
    float               min_spacing = 0.0F; // poisson: smallest gap (<= spacing)
    float               jitter = 0.0F;      // regular: 0..1 of a spacing
    float               phase = 0.0F;       // distance of the first placement from the start
    bool                fit_to_ends = false; // stretch the spacing to land on both ends
    float               start_margin = 0.0F; // metres left empty at each curve / edge start
    float               end_margin = 0.0F;
    std::vector<ScatterBand> bands{}; // empty: one band on the centre line
    ScatterAlign        align = ScatterAlign::tangent;
    float               yaw_jitter_deg = 0.0F; // tangent / frame: +- this yaw about up
    std::uint32_t       skip_tags = 0; // skip where the spline's tags share a bit
    bool operator==(const ScatterCurve&) const = default;
};

// A piece of a compiled world-space curve to place along: [t0, t1] in curve
// parameter (a whole spline, or one curve-network edge; on a closed curve t1
// may exceed max_param: the piece runs over the seam). `key` seeds its
// randomness (the spline / edge id, stable across edits of other pieces).
// node_a / node_b name the network nodes at its ends (k_no_node: none), so a
// node shared by several edges gets one placement, not one per edge.
inline constexpr std::uint32_t k_no_node = 0xFFFFFFFFU;
struct ScatterCurveRange {
    const spline::Curve* curve = nullptr;
    float         t0 = 0.0F;
    float         t1 = 0.0F;
    std::uint64_t key = 0;
    std::uint32_t node_a = k_no_node;
    std::uint32_t node_b = k_no_node;
    bool          drape = true; // take y from the ground (the spline's follow_ground)
};

// ---------------------------------------------------------------------------
// Surface domain
// ---------------------------------------------------------------------------

struct ScatterSurface {
    // "primitive:<shape>" (cube, sphere, plane, cylinder, cone, capsule; the
    // unit meshes Primitive uses) or an id the SurfaceMeshResolver knows
    // (R23.2 DynamicMesh ids). The mesh is in the scatter entity's frame.
    std::string mesh = "primitive:cube";
    float       density = 1.0F;     // placements per m^2 of (world) surface
    float       min_spacing = 0.0F; // metres, 3D
    // Keep faces whose normal makes an angle in [x, y] degrees with world up:
    // [0, 30] upward faces (moss), [80, 100] walls (ivy roots).
    glm::vec2   normal_deg{0.0F, 180.0F};
    bool operator==(const ScatterSurface&) const = default;
};

// ---------------------------------------------------------------------------
// Masks
// ---------------------------------------------------------------------------

enum class ScatterMaskKind : std::uint8_t {
    curve,   // within `distance` (+ width_factor x half width) of curves, in XZ
    polygon, // inside a world XZ polygon, outset by `distance`
    box,     // inside a world box (centre, half_extents, yaw about +Y)
    sphere,  // within `radius` of `centre`
    paint,   // terrain paint `channel` weight within `range`
};
enum class ScatterMaskMode : std::uint8_t { exclude, include };

struct ScatterMask {
    ScatterMaskKind        kind = ScatterMaskKind::curve;
    ScatterMaskMode        mode = ScatterMaskMode::exclude;
    ScatterCurveRef        curve{};             // curve
    float                  distance = 1.0F;     // curve / polygon, metres
    float                  width_factor = 0.0F; // curve
    std::vector<glm::vec2> polygon{};           // polygon (world XZ ring)
    glm::vec3              centre{0.0F};        // box / sphere (world)
    glm::vec3              half_extents{1.0F};  // box
    float                  yaw_deg = 0.0F;      // box
    float                  radius = 1.0F;       // sphere
    std::uint32_t          channel = 0;         // paint (0 dirt, 1 gravel, 2 soil, 3 grass)
    glm::vec2              range{0.5F, 1.0F};   // paint weights counted as inside
    bool operator==(const ScatterMask&) const = default;
};

inline constexpr std::size_t k_scatter_max_masks = 64;
inline constexpr std::size_t k_scatter_max_polygon_points = 1024;

// Masks with their curves resolved (world-space). A candidate is kept when it
// is inside no exclude mask and, if there are include masks, inside one.
struct ScatterMaskSet {
    struct Entry {
        const ScatterMask*         mask = nullptr;
        std::vector<spline::Curve> curves{}; // kind == curve
    };
    std::vector<Entry> entries{};
    [[nodiscard]] bool empty() const { return entries.empty(); }
};

[[nodiscard]] bool mask_contains(const ScatterMaskSet::Entry& entry, const glm::vec3& world,
                                 const ScatterGround& ground);
[[nodiscard]] bool masks_accept(const ScatterMaskSet& masks, const glm::vec3& world,
                                const ScatterGround& ground);

// ---------------------------------------------------------------------------
// Brush
// ---------------------------------------------------------------------------

enum class ScatterStrokeOp : std::uint8_t { add, erase };

// A dab: add up to round(density x pi r^2) placements inside the circle
// (never closer than the brush's min_spacing to any placement), or erase a
// `strength` fraction of the placements inside it. `centre` is an XZ offset
// from the brush entity's world position, so the layer moves with it.
struct ScatterStroke {
    ScatterStrokeOp op = ScatterStrokeOp::add;
    glm::vec2       centre{0.0F};
    float           radius = 2.0F;
    float           density = 0.5F; // add: per m^2
    float           strength = 1.0F; // erase: fraction removed, 0..1
    std::uint32_t   seed = 1;
    bool operator==(const ScatterStroke&) const = default;
};

inline constexpr std::size_t k_scatter_max_strokes = 65536;
inline constexpr float       k_scatter_max_stroke_radius = 1000.0F;

// ---------------------------------------------------------------------------
// Generation (world space)
// ---------------------------------------------------------------------------

// Sine and cosine of 2 pi x `turns`, from a fixed polynomial (no libm):
// bit-identical everywhere, within 1e-7 of the true values.
[[nodiscard]] glm::vec2 turn_sincos(float turns); // (sin, cos)

// Distances along [a, b] (arc length) the curve domain places at, before tag
// and ground tests, for one band with spacing `spacing` and phase `phase`.
// `closed_loop`: the range is a whole closed curve (b is a; no duplicate).
// `pin_a` / `pin_b`: a sample exactly at a / b is not jittered (it sits on a
// network node shared with other edges). A zero-length range gives one
// distance (none when closed). Exposed for tests (spacing / jitter bounds).
[[nodiscard]] std::vector<float> curve_distances(const ScatterCurve& c, float a, float b, float spacing,
                                                 float phase, bool closed_loop, std::uint64_t stream,
                                                 std::size_t limit, bool pin_a = false, bool pin_b = false);

// Placements along the given curve ranges. A draped range takes its heights
// and normals from ground.sample (a candidate without ground is skipped);
// without a sampler, and for undraped ranges, the curve's own height is the
// ground.
[[nodiscard]] std::vector<ScatterPlacement>
curve_placements(const ScatterCurve& curve, std::span<const ScatterCurveRange> ranges, const ScatterStyle& style,
                 std::uint32_t seed, const ScatterGround& ground, const ScatterMaskSet& masks, std::size_t limit);

// Placements on `mesh` (its owner's local frame), transformed by `to_world`.
[[nodiscard]] std::vector<ScatterPlacement>
surface_placements(const ScatterSurface& surface, const SurfaceMesh& mesh, const glm::mat4& to_world,
                   const ScatterStyle& style, std::uint32_t seed, const ScatterGround& ground,
                   const ScatterMaskSet& masks, std::size_t limit);

// Applies one stroke to `placements` (world space, in place). Adds use
// `style`, sample the ground at each candidate and respect the masks.
// `origin` is the brush entity's world position (the stroke centre's frame).
void apply_stroke(std::vector<ScatterPlacement>& placements, const ScatterStroke& stroke,
                  const ScatterStyle& style, float min_spacing, const glm::vec3& origin,
                  const ScatterGround& ground, const ScatterMaskSet& masks, std::size_t limit);

// The built-in surface meshes ("primitive:<shape>"), or nullptr.
[[nodiscard]] std::shared_ptr<const SurfaceMesh> primitive_surface(std::string_view id);

} // namespace engine::scene
