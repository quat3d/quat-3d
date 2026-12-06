#pragma once

// Probe-grid math of the tier-0 radiance cache (R15.1): where the probes of
// the camera-centred irradiance volume sit, where each one is stored, which
// ones a scroll brings in, how a probe's octahedral atlas tile maps texels to
// directions (and its one-texel border to interior texels), the per-frame ray
// directions, and the voxel volume the tier-0 tracer marches. The CPU
// reference of lib/probe_volume.slang and lib/gi_voxels.slang, which mirror
// these functions; the GPU constants built here are what both read.
//
// References: Majercik, Guertin, Nowrouzezahrai, McGuire, "Dynamic Diffuse
// Global Illumination with Ray-Traced Irradiance Fields", JCGT 8(2), 2019
// (octahedral irradiance and mean / mean-squared distance atlases, spherical
// Fibonacci rays under a random rotation, hysteresis); Majercik, Marrs,
// Spjut, McGuire, "Scaling Probe-Based Real-Time Dynamic Global Illumination
// for Production", JCGT 10(2), 2021 (probe relocation and classification,
// infinite scrolling volumes); Cigolle et al., "A Survey of Efficient
// Representations for Independent Unit Vectors", JCGT 3(2), 2014
// (octahedral encoding).

#include <array>
#include <cstdint>
#include <span>

#include <glm/glm.hpp>

#include "engine/renderer/gi_settings.hpp"

namespace engine::renderer {

// Interior texels per side of a probe's atlas tile (DDGI's 6x6 irradiance and
// 14x14 distance tiles); every tile carries a one-texel border on each side
// for bilinear filtering across the octahedron's edges.
inline constexpr int k_irradiance_texels = 6;
inline constexpr int k_visibility_texels = 14;

// The volume's probes: counts per axis, spacing and the absolute lattice
// coordinate of its minimum probe. Probe `local` (0 <= local < counts) sits
// at (base + local) * spacing in world space (before relocation).
struct ProbeGrid {
    glm::ivec3 counts{16, 8, 16};
    float      spacing = 1.5F;
    glm::ivec3 base{0};

    [[nodiscard]] int probe_count() const { return counts.x * counts.y * counts.z; }
    [[nodiscard]] glm::vec3 extent() const { return glm::vec3(counts - 1) * spacing; }
    [[nodiscard]] glm::vec3 min_corner() const { return glm::vec3(base) * spacing; }
    [[nodiscard]] bool operator==(const ProbeGrid&) const = default;
};

// The grid of `settings` around `camera` at cascade `level` (spacing x
// 2^level). With `previous` (same counts and spacing) the volume only
// scrolls once the camera is more than 0.75 of a spacing from its centre
// along an axis, so a camera hovering at a cell boundary does not scroll
// probes out and back in every frame.
[[nodiscard]] ProbeGrid probe_grid_around(const GiSettings& settings, const glm::vec3& camera,
                                          const ProbeGrid* previous = nullptr, int level = 0);

// Cascades (Majercik et al. 2021's volume cascades as clipmaps): level k has
// the same probe counts at 2^k times the spacing, all centred on the camera,
// so the finest level covers the near field and each coarser one a volume
// twice as wide. Levels share the atlases, stacked in rows.
inline constexpr int k_max_cascades = 3;
struct ProbeCascade {
    std::array<ProbeGrid, k_max_cascades> levels{};
    int count = 1;

    [[nodiscard]] const ProbeGrid& finest() const { return levels[0]; }
    [[nodiscard]] int probes_per_level() const { return levels[0].probe_count(); }
    [[nodiscard]] int probe_count() const { return count * probes_per_level(); }
    [[nodiscard]] bool operator==(const ProbeCascade&) const = default;
};
[[nodiscard]] ProbeCascade probe_cascade_around(const GiSettings& settings,
                                                const glm::vec3& camera,
                                                const ProbeCascade* previous = nullptr);

// World position of probe `local` (unrelocated).
[[nodiscard]] glm::vec3 probe_position(const ProbeGrid& grid, const glm::ivec3& local);

// Storage slot of probe `local`: its absolute lattice coordinate wrapped into
// the counts (toroidal addressing), so a probe keeps its slot, and its
// history, while the volume scrolls; only probes entering reuse the slots of
// those that left.
[[nodiscard]] glm::ivec3 probe_storage(const ProbeGrid& grid, const glm::ivec3& local);

// Linear index of a storage slot of cascade `level`: the row of the
// ray-results image (levels follow one another).
[[nodiscard]] std::uint32_t probe_linear_index(const glm::ivec3& counts, const glm::ivec3& slot,
                                               int level = 0);

// Atlas tile (column, row) of a storage slot: columns run x then y, rows z,
// the levels' rows stacked.
[[nodiscard]] glm::ivec2 probe_tile(const glm::ivec3& counts, const glm::ivec3& slot,
                                    int level = 0);

// Atlas extent in texels for tiles of `interior` texels plus borders.
[[nodiscard]] glm::ivec2 probe_atlas_extent(const glm::ivec3& counts, int interior,
                                            int levels = 1);

// True when probe `local` of `grid` was not inside `previous_base`'s volume
// (same counts): it scrolled in and starts without history.
[[nodiscard]] bool probe_scrolled_in(const ProbeGrid& grid, const glm::ivec3& previous_base,
                                     const glm::ivec3& local);

// Octahedral map of the unit sphere onto [-1, 1]^2 (z-up octahedron folded
// over its lower half), as DDGI stores probes.
[[nodiscard]] glm::vec2 oct_encode(const glm::vec3& dir);
[[nodiscard]] glm::vec3 oct_decode(const glm::vec2& uv);

// Direction at the centre of interior texel `texel` (0 <= texel < interior).
[[nodiscard]] glm::vec3 oct_texel_direction(const glm::ivec2& texel, int interior);

// Interior texel whose value the bordered-tile texel `texel` (0 <= texel <
// interior + 2, with the border at 0 and interior + 1) holds: itself for an
// interior texel, its mirror across the octahedron's folded edge for a border
// texel, so bilinear taps across a tile edge read the neighbouring
// directions.
[[nodiscard]] glm::ivec2 oct_border_source(const glm::ivec2& texel, int interior);

// Ray `i` of `n` on the unit sphere: a spherical Fibonacci point set (evenly
// spread for any n).
[[nodiscard]] glm::vec3 spherical_fibonacci(std::uint32_t i, std::uint32_t n);

// A uniformly random rotation from `seed` (Shoemake's quaternion), applied
// to the ray set each frame so probes integrate new directions over time.
[[nodiscard]] glm::mat3 random_rotation(std::uint32_t seed);

// The tier-0 tracer's voxel volume: `dims` voxels of `voxel_size` metres from
// lattice voxel `base`, covering the probe volume and a margin of the same
// size around it (rays leave the probe volume before they leave the voxels).
// Voxels are a third of a probe spacing unless the dimension caps
// (k_voxel_dims_max) force them larger.
inline constexpr glm::ivec3 k_voxel_dims_max{128, 64, 128};
struct VoxelVolume {
    glm::ivec3 dims{0};
    float      voxel_size = 0.0F;
    glm::ivec3 base{0};

    [[nodiscard]] glm::vec3 min_corner() const { return glm::vec3(base) * voxel_size; }
    [[nodiscard]] int voxel_count() const { return dims.x * dims.y * dims.z; }
    [[nodiscard]] bool operator==(const VoxelVolume&) const = default;
};
[[nodiscard]] VoxelVolume voxel_volume_for(const ProbeGrid& grid);

// Boxes one voxelisation of a level rebuilds at most (VOXEL_MAX_CLIPS in
// lib/gi_voxels.slang; voxel_regions.hpp).
inline constexpr int k_voxel_clip_slots = 4;

// The voxel scene's GPU constants (std140, 208 bytes; mirrors
// VoxelSceneConstants in lib/gi_voxels.slang).
struct GpuVoxelScene {
    glm::ivec4 base{0};  // xyz lattice voxel of the minimum corner, w voxel count
    glm::ivec4 dims{0};  // xyz voxels per axis, w the level's z offset in the images
    glm::vec4  voxel{0.0F}; // x voxel size m, y 1 / voxel size
    glm::vec4  terrain_albedo{0.0F}; // rgb the terrain's mean diffuse albedo
    glm::ivec4 clips{0}; // x the clip boxes this voxelisation rebuilds
    // The boxes: first and last voxel (inclusive, volume indices).
    std::array<glm::ivec4, k_voxel_clip_slots> clip_lo{};
    std::array<glm::ivec4, k_voxel_clip_slots> clip_hi{};
};
static_assert(sizeof(GpuVoxelScene) == 208, "must match lib/gi_voxels.slang");

// A box of voxels, inclusive, in volume indices.
struct VoxelRegion {
    glm::ivec3 lo{0};
    glm::ivec3 hi{-1};
    [[nodiscard]] bool empty() const { return glm::any(glm::greaterThan(lo, hi)); }
    [[nodiscard]] glm::ivec3 size() const { return empty() ? glm::ivec3(0) : hi - lo + 1; }
};

// The whole volume.
[[nodiscard]] VoxelRegion full_region(const VoxelVolume& volume);
// The voxels a world-space box touches, grown by `margin` voxels and clipped
// to the volume (empty when it misses).
[[nodiscard]] VoxelRegion region_of_box(const VoxelVolume& volume, const glm::vec3& lo,
                                        const glm::vec3& hi, int margin);
// The smallest region holding both.
[[nodiscard]] VoxelRegion region_union(const VoxelRegion& a, const VoxelRegion& b);

// `clips`: the boxes this voxelisation rebuilds (at most k_voxel_clip_slots;
// empty ones are dropped). `z_offset`: the level's first z slice in the
// stacked volume images.
[[nodiscard]] GpuVoxelScene make_gpu_voxel_scene(const VoxelVolume& volume,
                                                 const glm::vec3& terrain_albedo,
                                                 std::span<const VoxelRegion> clips,
                                                 int z_offset = 0);

// The voxel cascade's GPU constants (std140, 640 bytes; mirrors
// VoxelCascadeConstants in lib/gi_voxels.slang).
struct GpuVoxelCascade {
    std::array<GpuVoxelScene, k_max_cascades> levels{};
    glm::ivec4 info{0}; // x levels
};
static_assert(sizeof(GpuVoxelCascade) == 640, "must match lib/gi_voxels.slang");

// One cascade level's GPU constants (std140, 48 bytes; mirrors ProbeLevel
// in lib/probe_volume.slang).
struct GpuProbeLevel {
    glm::ivec4 base{0};      // xyz lattice coordinate of probe (0,0,0)
    glm::ivec4 prev_base{0}; // xyz last frame's base
    glm::vec4  spacing{0.0F}; // x spacing m, y normal bias m, z view bias m, w edge fade m
};

// The probe volume's per-frame GPU constants (std140, 272 bytes; mirrors
// ProbeVolumeConstants in lib/probe_volume.slang).
struct GpuProbeVolume {
    glm::ivec4 counts{0}; // xyz probes per axis (every level), w probes per level
    glm::ivec4 info{0};   // x levels, y rays per probe, z frame, w 1 = every probe restarts
    glm::vec4  params{0.0F}; // x max ray distance m, y intensity, z relocation, w classification
    glm::vec4  blend{0.0F};  // x hysteresis, y enabled (0 = sample nothing),
                             // z the tracer's hit-distance error in spacings
    std::array<glm::vec4, 3> rotation{}; // this frame's ray rotation (columns)
    glm::ivec4 atlas{0};  // x irradiance interior, y visibility interior,
                          // z update period, w this frame's phase in it
    std::array<GpuProbeLevel, k_max_cascades> levels{};
};
static_assert(sizeof(GpuProbeVolume) == 272, "must match lib/probe_volume.slang");

// Amortised updates (GiSettings::update_period): the probe at absolute
// lattice coordinate `lattice` (its level's base + local) updates this frame
// when its phase (x + 11 y + 13 z) mod period equals this frame's (frame mod
// period). A probe without history (scrolled in, or after a restart) waits
// for its phase too, marked unset so lookups skip it (#670): no frame traces
// more than 1 / period of the probes, which a restart used to burst through.
// Neighbours along every axis differ in phase by 1, 11 or 13, none a
// multiple of any period up to 8, so no two face neighbours update on the
// same frame, and the phase of a probe does not change as the volume
// scrolls. Mirrors probe_updates in lib/probe_volume.slang.
[[nodiscard]] int probe_update_phase(const glm::ivec3& lattice, int period);
[[nodiscard]] bool probe_updates(const glm::ivec3& lattice, int period, std::uint32_t frame);

// Constants for `cascade` this frame; `previous` holds last frame's bases.
// `restart` drops every probe's history (first frame, settings change,
// camera cut). `distance_error` is the tracer's hit-distance error in probe
// spacings (RadianceTracer::hit_distance_error).
[[nodiscard]] GpuProbeVolume make_gpu_probe_volume(const ProbeCascade& cascade,
                                                   const ProbeCascade& previous, bool restart,
                                                   const GiSettings& settings,
                                                   std::uint32_t frame,
                                                   float distance_error = 0.0F);

} // namespace engine::renderer
