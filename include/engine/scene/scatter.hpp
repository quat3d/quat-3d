#pragma once

// Procedural scattering (ROADMAP R9.2): turns a Scatter component into the
// placements of the entity's InstancedMesh.
//
// Generation runs on the CPU, deliberately: it happens only when a scatter's
// parameters, transform or ground change (never per frame), Poisson-disc
// sampling (Bridson) is inherently sequential, and its consumers — per-
// instance culling, scene files, the remote API, the inspector — all read
// the placements on the CPU. A GPU path becomes worthwhile with GPU-driven
// culling (R9.4), where placements could live only in GPU memory; this
// deterministic implementation then stays the reference.
//
// Determinism: candidates depend only on (seed, area, density, spacing,
// pattern, max_instances) and are produced by a seeded PCG; each candidate's
// scale/yaw come from a hash of (seed, candidate index). The ground only
// decides which candidates survive, so streaming terrain in never moves the
// placements that already exist.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/scene/components.hpp"

namespace engine::terrain {
struct Heightmap;
}

namespace engine::scene {

// Hard cap on one scatter's placements (Scatter::max_instances is clamped to it).
inline constexpr std::uint32_t k_scatter_instance_limit = 100'000;

// GroundSample, ScatterGround and the R9.5 domains (curve, surface, masks,
// brush) are declared in scatter_domains.hpp (included by components.hpp).

// A terrain heightmap tile placed in the world: `origin` is its minimum
// corner (heights are offset by origin.y), as TerrainStreamer::tile_origin
// gives it. The map must outlive the ground built from it.
struct GroundTile {
    const terrain::Heightmap* map = nullptr;
    glm::vec3                 origin{0.0F};
};

// Ground over a set of tiles (a single editing tile, or the streamed window).
// Revisions fingerprint each overlapping tile's placement, size, height range
// and a sparse set of its heights.
[[nodiscard]] ScatterGround make_tile_ground(std::vector<GroundTile> tiles);

// The world XZ rectangle a scatter covers when its entity sits at `centre`.
struct ScatterRect {
    glm::vec2 min{0.0F};
    glm::vec2 max{0.0F};
};
[[nodiscard]] ScatterRect scatter_rect(const Scatter& scatter, const glm::vec3& centre);

// Candidate positions as XZ offsets (metres) from the area's centre, in
// generation order. Depends only on seed / area / size / radius / density /
// min_spacing / pattern / max_instances. Every pair is at least
// `min_spacing` apart; the count is round(density * area), capped by
// max_instances, or fewer when min_spacing cannot fit that many.
[[nodiscard]] std::vector<glm::vec2> scatter_candidates(const Scatter& scatter);

// Placements for an entity whose world matrix is `entity_world`, relative to
// the entity (entity_world * instance = world placement). The entity's
// translation is the area's centre; its rotation and scale are folded out of
// the instances (scatter entities should be uniformly scaled: a non-uniform
// scale would shear tilted placements). Rect and circle areas only (the
// curve and surface domains read other entities: scatter_system).
[[nodiscard]] std::vector<InstanceTransform>
generate_scatter(const Scatter& scatter, const glm::mat4& entity_world, const ScatterGround& ground);

// The same rect / circle placements in world space, filtered by `masks`.
[[nodiscard]] std::vector<ScatterPlacement> scatter_area_placements(const Scatter& scatter,
                                                                    const glm::mat4& entity_world,
                                                                    const ScatterGround& ground,
                                                                    const ScatterMaskSet& masks = {});

// World placements as instances relative to an entity with world matrix
// `entity_world` (empty for a singular or non-finite matrix).
[[nodiscard]] std::vector<InstanceTransform> to_instances(std::span<const ScatterPlacement> placements,
                                                          const glm::mat4& entity_world);

// Inputs scatter_system cannot find in the registry. `mesh` resolves
// ScatterSurface::mesh ids other than "primitive:<shape>" (R23.2's
// DynamicMesh store); empty: those surfaces place nothing.
struct ScatterSources {
    SurfaceMeshResolver mesh;
};

// Key of everything a generation depends on (never 0).
[[nodiscard]] std::uint64_t scatter_key(const Scatter& scatter, const glm::mat4& entity_world,
                                        std::uint64_t ground_revision);

// Regenerates every Scatter and / or ScatterBrush (with a Transform) whose
// key changed, writing InstancedMesh::instances: the Scatter's domain, then
// the brush strokes in order, all filtered by the entity's ScatterMasks.
// The key covers the components, the entity's world matrix, the ground under
// the covered area, every spline a curve domain or mask reads (content and
// world matrix) and the surface mesh revision. Reads Transform::world, so
// run it after transform_system. Returns the number of entities regenerated.
std::size_t scatter_system(entt::registry& registry, const ScatterGround& ground,
                           const ScatterSources& sources = {});

// The seed a new stroke gets when its caller gives none (remote, Lua,
// editor): a hash of the brush's stroke count and last seed, never 0, so
// repeating the same edits reproduces the same seeds.
[[nodiscard]] std::uint32_t next_stroke_seed(const ScatterBrush& brush);

// Reads a stroke's `op` (add | erase), `radius`, `density`, `strength` and
// `seed` from request parameters (the remote and script APIs share these
// checks; the centre is theirs to read). `has_seed` tells whether a seed was
// given (otherwise use next_stroke_seed). Errors are recorded on `fields`.
void read_stroke_options(core::JsonFields& fields, ScatterStroke& stroke, bool& has_seed);

// Removes the last `count` strokes (undo); returns how many were removed.
// scatter_system regenerates the layer exactly as it was before them.
std::size_t undo_strokes(ScatterBrush& brush, std::size_t count = 1);

// Why an entity's scatter placed nothing it was asked to (a curve domain
// with no matching spline, an unknown surface mesh, an invalid spline), or
// empty. Set by scatter_system.
struct ScatterStatus {
    std::string   warning;
    std::size_t   base = 0;    // placements from the Scatter's domain
    std::size_t   brushed = 0; // after the strokes
};

} // namespace engine::scene
