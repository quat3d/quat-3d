#pragma once

// TerrainCdlod — GPU-driven CDLOD terrain geometry (ROADMAP R27.2).
//
// F. Strugar, "Continuous Distance-Dependent Level of Detail for Rendering
// Heightmaps", JGGGT 14(4), 2009.
//
// Owns the height-page table (up to 128 pages: streamed near tiles and
// far-field levels, each an R32F image someone else owns, sampled through one
// image array), a min/max pyramid per page (terrain_bounds.slang, built on
// the GPU when a page arrives), the quadtree selection (terrain_lod_select
// .slang: one workgroup per view, camera and shadow casters) and the
// instanced 16x16-quad patch mesh the GBuffer and shadow pipelines draw with
// one indexed indirect command per bucket (bucket = page slot of a loaded
// tile, or the far bucket). Pipelines that draw it use draw_layout() as
// their descriptor set 1 (lib/terrain_cdlod_draw.slang).
//
// Per-frame inputs live in a ring of three slots (frame table, selection
// outputs, descriptors), so a frame never overwrites what an in-flight frame
// reads. Page slots are quarantined for the same three frames after release.
// The CPU reference of everything here is engine/terrain/cdlod.hpp and
// height_pages.hpp.

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/cdlod.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
struct LoadedShader;
} // namespace engine::rhi

namespace engine::renderer {

namespace detail {
struct ComputeKernel;
}

inline constexpr std::uint32_t cdlod_page_slots = 128;
inline constexpr std::uint32_t cdlod_far_bucket = cdlod_page_slots;
inline constexpr std::uint32_t cdlod_view_camera = 0;
inline constexpr std::uint32_t cdlod_view_shadow = 1;

class TerrainCdlod {
public:
    [[nodiscard]] static std::expected<TerrainCdlod, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const rhi::TransferContext& transfer, const std::string& cooked_shader_dir);

    TerrainCdlod();
    ~TerrainCdlod();
    TerrainCdlod(TerrainCdlod&&) noexcept;
    TerrainCdlod& operator=(TerrainCdlod&&) noexcept;
    TerrainCdlod(const TerrainCdlod&) = delete;
    TerrainCdlod& operator=(const TerrainCdlod&) = delete;

    [[nodiscard]] bool valid() const { return draw_layout_ != nullptr; }

    // --- Pages ------------------------------------------------------------
    // A height page: `view` (R32F, SHADER_READ_ONLY_OPTIMAL, metres) placed on
    // the CDLOD lattice. The image must stay alive until three frames after
    // release_page. Returns the slot, or nothing when all slots are taken.
    [[nodiscard]] std::optional<std::uint32_t> acquire_page(VkImageView view, glm::ivec2 origin,
                                                            float step,
                                                            std::uint32_t resolution);
    void release_page(std::uint32_t slot);
    // The page can be drawn this frame: its bounds are built, or build this
    // frame (a few pages per frame, picked by begin_frame). A page replacing
    // another (an edited tile, a recentred far level) keeps the old one drawn
    // until it is ready, so nothing drops out meanwhile.
    [[nodiscard]] bool page_ready(std::uint32_t slot) const;
    // Picks this frame's bounds builds among the pages acquired so far
    // (idempotent; begin_frame and prepare call it). Call it before
    // page_ready when pages were acquired since begin_frame.
    void pick_builds();
    // Free slots (not taken, not quarantined).
    [[nodiscard]] std::uint32_t free_pages() const;

    // --- Frame ------------------------------------------------------------
    struct NearTile {
        glm::ivec2    coord{0, 0};
        std::uint32_t slot = 0;
        float         presence = 1.0F;
    };
    struct FrameDesc {
        terrain::CdlodLevels levels{};
        float                near_band = 256.0F;          // lattice units
        float                far_band_fraction = 0.125F;
        glm::vec3            camera{0.0F};                // world
        glm::vec3            anchor{0.0F};                // tile (0,0)'s centre, world
        std::span<const NearTile>      tiles;
        std::span<const std::uint32_t> far_slots;         // finest first
        glm::mat4 view_proj{1.0F};                        // world, jittered
        // World-space shadow-caster volume (view 1); none: no shadow selection.
        std::optional<glm::mat4> shadow_cull_view_proj;
    };

    // Once per frame, before prepare(): advances the ring and the quarantine,
    // and picks the pages whose bounds build this frame.
    void begin_frame();
    // Writes this frame's selection inputs. False when nothing can be drawn
    // (no pages); then add_select / the draws must be skipped this frame.
    [[nodiscard]] bool prepare(const FrameDesc& desc);
    // Records the bounds builds of new pages and the selection.
    void add_select(rhi::RenderGraph& graph);

    // Graph resources of this frame's selection, for the drawing passes to
    // declare: draws (buffer_read_indirect), patches + offsets (buffer_read_vertex).
    struct Outputs {
        rhi::ResourceHandle draws;
        rhi::ResourceHandle patches;
        rhi::ResourceHandle offsets;
    };
    [[nodiscard]] const Outputs& outputs() const { return outputs_; }

    // The layout of the CDLOD draw resources (lib/terrain_cdlod_draw.slang's
    // `g_cdlod` ParameterBlock), from reflection.
    [[nodiscard]] const rhi::DescriptorSetLayout& draw_layout() const { return *draw_layout_; }
    // The set layouts of a pipeline that reads the CDLOD block through
    // `shader`: Slang places the block after the shader's own globals, so it
    // is set 1 after `own` (the shader's set 0) or, for a shader without
    // globals, set 0 alone. `draw_set` receives the block's set for bind().
    // Fails when reflection places the block anywhere else.
    [[nodiscard]] std::expected<std::vector<VkDescriptorSetLayout>, core::Error>
    pipeline_set_layouts(const rhi::LoadedShader& shader, const rhi::DescriptorSetLayout& own,
                         std::uint32_t& draw_set) const;
    // Binds the CDLOD set as set `draw_set` (pipeline_set_layouts), after
    // `set0` when it is 1 (one call: binding descriptor buffers replaces the
    // bound ones), and the patch index buffer. Compute consumers of the
    // selection pass VK_PIPELINE_BIND_POINT_COMPUTE.
    void bind(VkCommandBuffer cmd, VkPipelineLayout layout, std::uint32_t draw_set,
              const rhi::DescriptorBuffer* set0,
              VkPipelineBindPoint bind_point = VK_PIPELINE_BIND_POINT_GRAPHICS) const;
    // Draws bucket `bucket` (a page slot, or cdlod_far_bucket) of `view`.
    void draw(VkCommandBuffer cmd, std::uint32_t view, std::uint32_t bucket) const;

    // Camera-relative transform: `m` * translate(camera), formed in double so
    // a far-from-origin camera keeps full precision.
    [[nodiscard]] static glm::mat4 relative(const glm::mat4& m, const glm::vec3& camera);

    // The frame's lattice origin and eye (tests, tools): set by prepare().
    [[nodiscard]] glm::ivec2 frame_origin() const { return frame_origin_; }
    // Camera patches selected two frames ago (16x16 quads, 512 triangles
    // each); nothing before the first frames or on a read failure.
    [[nodiscard]] std::optional<std::uint32_t> patch_count() const;
    // This frame's selection buffers (tests): patches / offsets.
    [[nodiscard]] const rhi::GpuBuffer& patches_buffer() const;
    [[nodiscard]] const rhi::GpuBuffer& offsets_buffer() const;

private:
    struct Page {
        bool            used = false;
        int             quarantine = 0;
        bool            bounds_dirty = false;
        VkImageView     view = VK_NULL_HANDLE;
        glm::ivec2      origin{0};
        float           step = 1.0F;
        std::uint32_t   resolution = 0;
    };
    struct Slot {
        rhi::GpuBuffer        frame;   // host-written FrameGpu
        rhi::GpuBuffer        nodes;
        rhi::GpuBuffer        scratch;
        rhi::GpuBuffer        patches;
        rhi::GpuBuffer        draws;
        rhi::GpuBuffer        offsets;
        rhi::DescriptorBuffer select_set;
        rhi::DescriptorBuffer bounds_set;
        rhi::DescriptorBuffer draw_set;
    };

    const rhi::Device*             device_ = nullptr;
    // Heap-held: descriptor buffers point at the functions and layouts they
    // were created with, and TerrainCdlod moves.
    std::unique_ptr<rhi::DescriptorBufferFunctions> db_fns_;
    std::unique_ptr<detail::ComputeKernel> select_;
    std::unique_ptr<detail::ComputeKernel> bounds_;        // level-0 cells
    std::unique_ptr<detail::ComputeKernel> bounds_reduce_; // 2x2 reductions
    std::unique_ptr<rhi::DescriptorSetLayout> draw_layout_;
    std::array<std::uint32_t, 4>   draw_slots_{}; // reflected bindings (terrain_cdlod.cpp DrawSlot)
    rhi::GpuBuffer                 indices_;
    rhi::GpuBuffer                 bounds_buffer_;
    rhi::GpuImage                  dummy_image_;
    rhi::ImageView                 dummy_view_;
    std::array<Page, cdlod_page_slots> pages_{};
    std::array<Slot, 3>            ring_;
    std::uint32_t                  ring_index_ = 0;
    std::uint32_t                  views_ = 1;      // views selected this frame
    std::vector<std::uint32_t>     building_;       // pages whose bounds build this frame
    Outputs                        outputs_{};
    glm::ivec2                     frame_origin_{0};
    bool                           prepared_ = false;

    [[nodiscard]] std::expected<void, core::Error> create_slot(rhi::GpuAllocator& allocator,
                                                               Slot& slot);
    void write_sets(Slot& slot);
};

} // namespace engine::renderer
