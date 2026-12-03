#pragma once

// VoxelTracer — tier 0 of R15's radiance cache (radiance_cache.hpp): traces
// the probes' rays through a voxel scene in compute, so it runs on every
// GPU the engine supports, MoltenVK and software rasterisers included (no
// ray-tracing hardware, geometry shaders or conservative rasterisation).
//
// The voxel scene covers the probe volume and a margin of its own size
// around it (voxel_volume_for): mean diffuse albedo, normal and emission per
// voxel, voxelised from the frame's meshes (triangles balanced across each
// workgroup, Schwarz & Seidel 2010's conservative triangle / box test, attributes
// averaged with integer atomics as Crassin & Green 2012) and from the
// terrain's height tiles. The volume is stored toroidally (voxel_regions.hpp,
// R15.2): a scroll rebuilds only the slabs that entered; when draws move,
// appear, disappear or deform (skinned meshes, from the skinning pass's
// output) or terrain tiles stream in or out, only the voxels around their
// old and new footprints are re-voxelised and resolved, so a static scene
// voxelises once and one moving object costs its own region. Rays
// march it with Amanatides & Woo's 3D-DDA (lib/gi_voxels.slang,
// gi_probe_trace.slang).
//
// Limits of tier 0: surfaces are resolved to a third of a probe spacing
// (per level); beyond the coarsest voxel volume only the terrain tiles
// occlude and reflect.

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>

#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/radiance_cache.hpp"
#include "engine/renderer/terrain_height_source.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class GpuImage;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

inline constexpr VkFormat gi_voxel_albedo_format = VK_FORMAT_R8G8B8A8_UNORM;     // rgb albedo, a solid
// rgb the mean normal x 127 + 128 (0 is exactly 128), a its coherence.
inline constexpr VkFormat gi_voxel_normal_format = VK_FORMAT_R8G8B8A8_UNORM;
inline constexpr VkFormat gi_voxel_emission_format = VK_FORMAT_R16G16B16A16_SFLOAT; // emission
// xyz the mean surface point in the voxel (a = 1: surfaces that agree, a
// plane) or the voxel's surface box in 1/16 slices, first | last << 4 per
// axis (a = 128/255: surfaces facing several ways); lib/gi_voxels.slang.
inline constexpr VkFormat gi_voxel_position_format = VK_FORMAT_R8G8B8A8_UNORM;

// Base-colour textures one voxelisation binds (gi_voxelize.slang); draws
// past them voxelise with their base colour factor alone.
inline constexpr std::uint32_t gi_voxel_texture_slots = 64;

// What the voxel scene is built from this frame.
struct VoxelSceneInputs {
    // The frame's opaque draws, unculled or culled against the coarsest voxel
    // volume (skinned draws voxelise from their skinned vertices).
    const InstancedDrawList* draws = nullptr;
    // Terrain height tiles (TerrainPass::height_tiles); tiles outside the
    // voxel volume are skipped.
    std::span<const TerrainHeightTile> terrain{};
    glm::vec3 terrain_albedo{0.28F, 0.25F, 0.2F}; // the terrain's mean diffuse albedo
};

class VoxelTracer final : public RadianceTracer {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<VoxelTracer>, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, std::uint32_t frames_in_flight);

    VoxelTracer();
    ~VoxelTracer() override;

    // Places the voxel scene for `cascade` and re-voxelises what moved or
    // changed. Call before ProbeVolume::update in the same graph.
    [[nodiscard]] std::expected<void, core::Error>
    prepare(rhi::RenderGraph& graph, std::uint32_t slot, const ProbeCascade& cascade,
            const VoxelSceneInputs& inputs);

    [[nodiscard]] std::expected<void, core::Error>
    trace(rhi::RenderGraph& graph, const ProbeTraceFrame& frame) override;

    // Half a voxel of the level's voxel volume (voxel_volume_for), in probe
    // spacings: a hit lands on its voxel's mean surface plane, which may sit
    // that far from the surface itself.
    [[nodiscard]] float hit_distance_error() const override;

    // Voxelisations recorded so far (tests: a static scene voxelises once);
    // the boxes of voxels the last prepare() rebuilt (none: nothing), which
    // are the slabs a scroll brought in and the box around what changed
    // (R15.2), and their bounding region (empty: none).
    [[nodiscard]] std::uint64_t voxelisations() const;
    [[nodiscard]] std::span<const VoxelRegion> last_regions(int level = 0) const;
    [[nodiscard]] VoxelRegion last_region(int level = 0) const;
    [[nodiscard]] const VoxelVolume& volume(int level = 0) const;
    // The resolved albedo volume (gi_voxel_albedo_format, the levels stacked
    // along z), idle in SHADER_READ_ONLY_OPTIMAL between frames; for tests
    // and debug views. Null before the first prepare().
    [[nodiscard]] const rhi::GpuImage* albedo_volume() const;
    // The resolved surface-position volume (gi_voxel_position_format), like
    // albedo_volume().
    [[nodiscard]] const rhi::GpuImage* position_volume() const;
    // The resolved normal (gi_voxel_normal_format) and emission
    // (gi_voxel_emission_format) volumes, like albedo_volume().
    [[nodiscard]] const rhi::GpuImage* normal_volume() const;
    [[nodiscard]] const rhi::GpuImage* emission_volume() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace engine::renderer
