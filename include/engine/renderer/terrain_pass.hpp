#pragma once

// TerrainPass — heightmap terrain into the GBuffer and the sun's cascades
// (Phase 12, R27.2 CDLOD).
//
// Renders the terrain into the existing GBuffer right after the mesh pass
// (same attachments, LOAD instead of CLEAR), so the deferred lighting/shadow/
// IBL stack shades terrain like any other geometry. Geometry is CDLOD
// (TerrainCdlod, Strugar 2009): a GPU-selected quadtree of instanced patches
// over the streamed tiles and, with a far field, camera-centred far-field
// levels out to the horizon, morphed by distance so nothing pops or cracks.
// One indexed indirect draw per bucket: each loaded tile (its set 0 carries
// the tile's material resources) and the far field.
//
// One instance is shared by both frame slots: TerrainCdlod rings its
// per-frame data, tile and far images are retired until in-flight frames are
// done with them. Tiles stream without pops: a new tile's presence fades in
// over a few frames and a removed one fades out before its image is retired
// (only with a far field to blend with; a bounded world swaps at once).
//
// GPU synthesis (R10.2): tile_generator() generates tiles with the
// TerrainSynthPass, recorded by add_to_graph; the GPU writes the very image
// this pass samples, and set_tile() adopts it (Heightmap::gpu_tile) instead
// of uploading the read-back heights again.
//
// Terrain edits (G19.1) reach the pass through the tiles: set_tile uploads a
// map's edited heights and its RGBA8 paint (material weights + grass mask,
// binding 2), which terrain.slang blends over the procedural splat and the
// grass pass reads as a density mask (TerrainHeightTile::paint).
//
// Terrain casts into the sun's cascaded shadow map through shadow_casters()
// (R12): the patches selected for the shadow-caster volume at the camera's
// LOD, drawn by terrain_shadow.slang inside every cascade.

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/core/generation.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/pick_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/renderer/terrain_attributes.hpp"
#include "engine/renderer/terrain_gpu_tiles.hpp"
#include "engine/renderer/terrain_material_gpu.hpp"
#include "engine/renderer/terrain_textures.hpp"
#include "engine/renderer/terrain_height_source.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/renderer/terrain_cdlod.hpp"
#include "engine/terrain/cdlod.hpp"
#include "engine/terrain/far_field.hpp"
#include "engine/terrain/heightmap.hpp"
#include "engine/terrain/material.hpp"
#include "engine/terrain/streamer.hpp"
#include "engine/terrain/tile_generator.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
}

namespace engine::renderer {

// Seconds a streamed tile takes to fade in (and out) against the far field
// (time, not frames: the same at any frame rate).
inline constexpr float terrain_fade_seconds = 0.4F;

class TerrainPass {
public:
    [[nodiscard]] static std::expected<TerrainPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const rhi::TransferContext& transfer, const std::string& cooked_shader_dir);

    TerrainPass() = default;
    TerrainPass(TerrainPass&&) noexcept = default;
    TerrainPass& operator=(TerrainPass&&) noexcept = default;
    TerrainPass(const TerrainPass&) = delete;
    TerrainPass& operator=(const TerrainPass&) = delete;

    // Upload a generated tile at grid coordinate `coord` (R32F, metres). Never
    // stalls the pipeline: a fresh image is created and any tile it replaces
    // stays drawn until the new one's bounds are built, then is retired
    // (destroyed a few frames later, once in-flight frames are done).
    // A GPU-synthesised map (gpu_tile != 0) adopts the image the GPU already
    // wrote; it is uploaded from `heights` only if that image has expired.
    [[nodiscard]] std::expected<void, core::Error>
    set_tile(const glm::ivec2& coord, const terrain::Heightmap& map,
             const rhi::TransferContext& transfer);

    // The GPU tile backend (R10.2) for TerrainStreamer::set_generator /
    // terrain::generate_tile_async; null when GPU synthesis is unavailable
    // (no compute shader, descriptor buffers...). Its tiles are synthesised
    // by add_to_graph, so their futures only progress while frames run.
    [[nodiscard]] terrain::TileGenerator* tile_generator() const { return gpu_tiles_.get(); }

    // The field-map image of a loaded vista tile (R27.1: flow, deposition,
    // wear, curvature; RGBA16 UNORM, SHADER_READ_ONLY_OPTIMAL, the heights'
    // grid), for terrain materials (R27.3) and vegetation (R27.6);
    // VK_NULL_HANDLE for classic tiles and tiles not loaded.
    [[nodiscard]] VkImage tile_fields(const glm::ivec2& coord) const {
        const auto it = tiles_.find(coord);
        return it == tiles_.end() ? VK_NULL_HANDLE : it->second.fields.handle();
    }

    // The layered material (R26.1) every tile is shaded with. Cheap when
    // unchanged (call every frame); a change re-uploads the material
    // constants and requests its texture sets, which load in the background
    // (untextured layers draw their procedural fallback meanwhile).
    void set_material(const terrain::TerrainMaterial& material);
    // Where texture sets are found (TerrainTextures::set_roots): the game
    // project (its own sets) and the engine's data root (built-in sets).
    void set_texture_roots(const std::filesystem::path& project_root,
                           const std::filesystem::path& engine_root) {
        if (textures_) textures_->set_roots(project_root, engine_root);
    }
    // Waits for the requested texture sets and applies them (tests, tools).
    void wait_for_textures();
    [[nodiscard]] const TerrainTextures* textures() const {
        return textures_ ? &*textures_ : nullptr;
    }

    // Retire a tile (streaming unload): it fades out first when a far field
    // is drawn. No-op for unknown coordinates.
    void remove_tile(const glm::ivec2& coord);

    // LOD configuration (R27.2). Cheap when unchanged; call before add_to_graph.
    void set_lod(const terrain::CdlodConfig& config);
    [[nodiscard]] const terrain::CdlodConfig& lod() const { return lod_config_; }
    // Far-field level `index` (finest first, < cdlod_gpu::max_far_levels):
    // uploads its heights and swaps it in; the old level is drawn until the
    // new one's bounds are built, then retired.
    [[nodiscard]] std::expected<void, core::Error>
    set_far_level(std::uint32_t index, const terrain::FarFieldStreamer::Level& level,
                  const rhi::TransferContext& transfer);
    // Drops every far-field level (the world turns bounded).
    void clear_far_levels();
    [[nodiscard]] std::size_t far_level_count() const { return far_.size(); }

    // Per-frame upkeep, whether or not terrain draws this frame (call once
    // per frame, before add_to_graph): retires replaced / removed tiles once
    // in-flight frames are done with them, and runs the GPU tile backend's
    // upkeep (cancellations, deliveries, freeing finished jobs' memory).
    // `dt_s`: seconds since the last tick (advances the tile fades).
    void tick(float dt_s);

    // Cancels GPU tiles not yet delivered (GpuTileSource::abandon): their
    // futures resolve to an invalid Heightmap without further frames.
    void abandon_pending_tiles() {
        if (gpu_tiles_) gpu_tiles_->abandon();
    }

    // Asynchronous work whose result the next frames will show: GPU tiles or
    // vista being synthesised, texture sets loading. Capture runs settle on
    // it (src/app/capture_settle.hpp).
    [[nodiscard]] bool async_busy() const {
        return (gpu_tiles_ && gpu_tiles_->busy()) || (textures_ && textures_->pending());
    }
    // A streamed tile is still fading in or out (terrain_fade_seconds).
    [[nodiscard]] bool fading() const;

    // Tiles to draw, or GPU tiles being synthesised (add_to_graph drives them).
    [[nodiscard]] bool has_tiles() const {
        return !tiles_.empty() || (gpu_tiles_ && gpu_tiles_->busy());
    }

    // The loaded tiles whose XZ footprint overlaps the disc (`centre`,
    // `radius`), nearest first, at most `max_tiles` — for passes that sample
    // the terrain on the GPU (grass). `anchor` as for add_to_graph. The views
    // stay valid until the frame after the tile is removed or replaced.
    [[nodiscard]] std::vector<TerrainHeightTile> height_tiles(const glm::vec2& centre,
                                                              float radius,
                                                              const glm::vec3& anchor,
                                                              std::size_t max_tiles) const;

    // A loaded tile's baked curvature / flow (RGBA8: r = concavity * 0.5 +
    // 0.5, g = flow), shader-readable once the frame that bakes it has run;
    // nullopt for an unknown tile or one too large to bake. For tests and
    // tools.
    struct TileAttributes {
        const rhi::GpuImage*  image = nullptr;
        const rhi::ImageView* view = nullptr;
        std::uint32_t         resolution = 0;
    };
    [[nodiscard]] std::optional<TileAttributes> tile_attributes(const glm::ivec2& coord) const;

    // Select and draw the terrain this frame. `anchor` is the world position
    // tile (0,0) is centred on (anchor.y offsets all heights); `snowline_m` is
    // the world height where snow takes over; `fov_y` and the extent give the
    // pixel footprint normals are filtered to. With `shadow_cull_view_proj`
    // (ShadowPass's caster volume) the shadow casters are selected too (see
    // shadow_casters). Call at most once per frame, after tick() (it also
    // records GPU tile synthesis), and declare AFTER the mesh pass — the
    // patches render into its GBuffer attachments.
    void add_to_graph(rhi::RenderGraph& graph, const renderer::GBufferTargets& gbuffer,
                      VkExtent2D extent, const glm::mat4& view_proj, const glm::vec3& camera_pos,
                      const glm::vec3& anchor, float snowline_m, float fov_y = 1.0F,
                      const glm::mat4* shadow_cull_view_proj = nullptr);

    // The pick pass (render.pick, pick_pass.hpp): draws the patches this
    // frame's add_to_graph selected for the camera into `targets` (loading
    // them; after the mesh pick), through `pick_vp` (pick_view_proj of the
    // unjittered camera), as id pick_id_terrain. No-op when the terrain drew
    // nothing this frame. The pick pipeline is created on the first call;
    // fails when it cannot be.
    // Creates the pick pipelines if they are not yet (add_pick_to_graph does
    // too): call before declaring a pick's targets, so a failure leaves the
    // graph untouched.
    [[nodiscard]] std::expected<void, core::Error> prepare_pick();
    [[nodiscard]] std::expected<void, core::Error> add_pick_to_graph(rhi::RenderGraph& graph,
                                                                     const PickTargets& targets,
                                                                     const glm::mat4& pick_vp);

    // This frame's sun-shadow casters (R12): the patches add_to_graph
    // selected for the caster volume, at the camera's LOD (identical surfaces,
    // no acne from a mismatch). Hand the result to ShadowPass::add_to_graph as
    // an extra caster; valid this frame only. It declares the selection's
    // outputs as reads, so the cascades are ordered after (and synchronised
    // with) terrain_lod_select. Empty when add_to_graph had no caster volume
    // or nothing to draw. The arguments are kept for callers; the volume is
    // the one add_to_graph was given.
    [[nodiscard]] ShadowCaster shadow_casters(const glm::mat4& cull_view_proj,
                                              const glm::vec3& camera_pos,
                                              const glm::vec3& anchor);

    // Selection outputs and page table of this frame (tests).
    [[nodiscard]] const TerrainCdlod& cdlod() const { return cdlod_; }

private:
    const rhi::Device* device_    = nullptr;
    rhi::GpuAllocator* allocator_ = nullptr;

    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout       layout_;
    std::array<std::uint32_t, 9>   tile_slots_{}; // reflected bindings (terrain_detail::TileSlot)
    rhi::ManagedPipeline           pipeline_;
    std::uint32_t                  draw_set_ = 1; // the CDLOD block's set in terrain.slang
    rhi::Sampler                   sampler_;
    // 1x1 RGBA8 "no paint, full grass" for tiles without edits.
    rhi::GpuImage                  default_paint_;
    rhi::ImageView                 default_paint_view_;

    // GPU tile synthesis; heap-held so tile_generator() stays valid on move.
    std::unique_ptr<GpuTileSource> gpu_tiles_;
    TerrainCdlod                   cdlod_;
    terrain::CdlodConfig           lod_config_{};
    terrain::CdlodLevels           lod_levels_{};

    struct Tile {
        rhi::GpuImage         image;
        rhi::GpuImage         fields; // vista tiles: RGBA16 UNORM field maps (terrain_fields.hpp)
        rhi::ImageView        fields_view;
        rhi::ImageView        view;
        // Curvature / flow (TerrainAttributeBaker); null: default_attributes_.
        rhi::GpuImage         attributes;
        rhi::ImageView        attributes_view;
        // Edit paint (G19.1): RGBA8 dirt / gravel / soil / grass mask; null
        // for an unpainted tile, which samples default_paint_ instead.
        rhi::GpuImage         paint;
        rhi::ImageView        paint_view;
        rhi::DescriptorBuffer descriptor;
        std::uint32_t         resolution = 0;
        // A new one for every tile built (a replaced tile is a new tile):
        // TerrainHeightTile::revision.
        std::uint64_t         revision = core::next_generation();
        float                 tile_size_m = 0.0F;
        float                 min_height = 0.0F;
        float                 max_height = 0.0F;
        std::optional<std::uint32_t> page; // TerrainCdlod slot
        float                 presence = 1.0F;
    };
    std::map<glm::ivec2, Tile, terrain::TileCoordLess> tiles_;
    // Removed tiles fading out (far field only).
    std::vector<std::pair<glm::ivec2, Tile>> fading_;
    // Replaced tiles (edits) still drawn until the replacement's page is
    // ready (TerrainCdlod::page_ready), so the cell never drops out.
    std::map<glm::ivec2, Tile, terrain::TileCoordLess> replaced_;
    // Unloaded/replaced tiles wait here until in-flight frames finish.
    std::vector<std::pair<int, Tile>> retired_;

    struct FarLevel {
        rhi::GpuImage image;
        rhi::ImageView view;
        std::uint32_t page = 0;
    };
    std::vector<std::optional<FarLevel>> far_;
    // Per index: the level a recentred one replaced, drawn until it is ready.
    std::vector<std::optional<FarLevel>> far_previous_;
    std::vector<std::pair<int, FarLevel>> retired_far_;
    void retire_far(FarLevel&& level);
    // Set 0 of the far bucket: a 1x1 heightmap and the layered material with
    // default paint / attributes (make_far_descriptor).
    rhi::GpuImage         far_image_;
    rhi::ImageView        far_view_;
    rhi::DescriptorBuffer far_descriptor_;
    bool                  far_descriptor_ready_ = false;

    [[nodiscard]] VkImageView tile_paint_view(const Tile& tile) const {
        return tile.paint_view.handle() != VK_NULL_HANDLE ? tile.paint_view.handle()
                                                          : default_paint_view_.handle();
    }
    // Buckets with something to draw this frame: page slot -> set 0.
    std::vector<std::pair<std::uint32_t, const rhi::DescriptorBuffer*>> buckets_;
    bool shadow_selected_ = false;

    [[nodiscard]] std::expected<void, core::Error>
    create_pipelines(rhi::PipelineCache& cache, const std::string& cooked_shader_dir);
    [[nodiscard]] std::expected<void, core::Error>
    create_shadow_pipeline(rhi::PipelineCache& cache, const std::string& cooked_shader_dir);
    void record_shadow(VkCommandBuffer cmd, std::uint32_t cascade, VkDeviceAddress cascades,
                       const glm::vec3& camera) const;
    void retire_tile(Tile&& tile);
    [[nodiscard]] bool far_drawn() const;
    // Builds this frame's page table input and buckets; false: nothing to draw.
    [[nodiscard]] bool prepare_frame(const glm::mat4& view_proj, const glm::vec3& camera_pos,
                                     const glm::vec3& anchor, const glm::mat4* shadow_cull);

    rhi::ManagedPipeline   shadow_pipeline_;     // terrain_shadow.slang, depth only
    std::uint32_t          shadow_draw_set_ = 0; // the CDLOD block's set in terrain_shadow.slang
    rhi::ManagedPipeline   pick_pipeline_;       // terrain.slang pick_main, created on the first pick
    rhi::PipelineCache*      cache_ = nullptr;          // non-owning (ensure_pick_pipeline)
    const rhi::LoadedShader* terrain_shader_ = nullptr; // cache-owned
    // What add_to_graph drew this frame, for add_pick_to_graph.
    struct PickFrame {
        bool      drawn = false;
        glm::vec3 camera_pos{0.0F};
        glm::vec4 camera{0.0F}; // TerrainDrawPush::camera
        glm::vec4 shade{0.0F};  // TerrainDrawPush::shade
    };
    PickFrame              pick_frame_;

    // Layered material (R26.1, terrain_pass_material.cpp).
    std::optional<TerrainTextures> textures_;
    TerrainAttributeBaker          attributes_;
    terrain::TerrainMaterial       material_;
    bool                           material_set_ = false;
    TerrainMaterialGpu             material_gpu_{};
    rhi::GpuBuffer                 material_buffer_; // host-visible uniform
    std::vector<std::pair<int, rhi::GpuBuffer>>        retired_buffers_;
    std::vector<std::pair<int, rhi::DescriptorBuffer>> retired_descriptors_;
    // 1x1 default: flat, dry attributes (the unpainted default is above).
    rhi::GpuImage                  default_attributes_;
    rhi::ImageView                 default_attributes_view_;

    [[nodiscard]] std::expected<void, core::Error>
    create_material_resources(const rhi::TransferContext& transfer);
    // Re-packs the material (texture slices may have changed) and, when the
    // constants differ, uploads a new buffer and rewrites every descriptor.
    void refresh_material(bool force);
    // Set 0 (terrain.slang bindings 0..8) over the given height, paint and
    // attribute views and the shared material constants and texture arrays.
    [[nodiscard]] std::expected<rhi::DescriptorBuffer, core::Error>
    make_set0(VkImageView heights, VkImageView paint, VkImageView attributes) const;
    [[nodiscard]] std::expected<rhi::DescriptorBuffer, core::Error>
    make_tile_descriptor(const Tile& tile) const;
    [[nodiscard]] std::expected<rhi::DescriptorBuffer, core::Error> make_far_descriptor() const;
    void rewrite_descriptors();
    // Height views of the tile at `coord` (`centre`) and its loaded
    // neighbours of the same resolution and size (attribute bake aprons).
    [[nodiscard]] TerrainAttributeBaker::Neighbourhood
    neighbourhood(const glm::ivec2& coord, VkImageView centre, std::uint32_t resolution,
                  float tile_size_m) const;
    // Re-bakes the attributes of the loaded neighbours of `coord` (a tile
    // arrived there: their aprons changed).
    void rebake_neighbours(const glm::ivec2& coord);
};

} // namespace engine::renderer
