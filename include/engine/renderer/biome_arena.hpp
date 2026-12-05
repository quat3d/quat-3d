#pragma once

// BiomeArena — the GPU biome placement's draw records (ROADMAP R14.4 PR 3).
//
// BiomePlacePass leaves each placement in its pool as 32 bytes. The instanced
// draw passes (the culler, GBuffer and shadow cascades) read InstanceData —
// model, normal matrix and LOD history key — so the arena holds one
// InstanceData per placement and part of its recipe's model, in a
// device-local buffer only the expansion pass (biome_expand.slang) writes.
// A placed (block, recipe) job is expanded once, in the frame it is placed
// (or its model or history slots change), not every frame; the draws then
// read the arena directly (renderer::InstanceSource::gpu), one draw per
// (recipe, part) over the arena chunks of every job of the recipe. As in
// Horizon Zero Dawn's placement (van Muijden, "GPU-Based Procedural
// Placement in Horizon Zero Dawn", GDC 2017), the placements never come back
// to the CPU: they are written on the GPU straight into what the GPU-driven
// draws read (Haar & Aaltonen 2015, the culler's structure).
//
// Memory: `capacity_chunks` chunks of scene::k_biome_chunk_instances
// records, 112 bytes each (render setting biome.arena_instances, 56 MiB by
// default); a job and part takes ceil(count / chunk) chunks. The placement
// planner admits jobs under this budget too (scene/biome_blocks.hpp), so the
// arena only runs short while freed chunks are in quarantine: freed chunks
// wait biome_place_ring frames (more than the frames in flight) before reuse,
// so no frame still drawing them sees them rewritten. A job that finds no
// free chunks is expanded on a later frame.
//
// Levels of detail (R9.4.2): each job and part keeps a range of LodSlots
// (one slot per placement, keyed by the biome, the job and the part) while
// it is placed; the expansion bakes the slots into the records, so a
// placement keeps its level history as blocks come and go. If the range
// changes (the slots ran out, or the count changed), the job is expanded
// anew into fresh chunks.
//
// Like BiomePlacePass, what prepare() stages commits only once the
// expansion is recorded; a frame prepared but not recorded is rolled back at
// the next prepare().

#include <array>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/biome_place_pass.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/foliage_wind.hpp"
#include "engine/renderer/foliage_wind_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/resource_handle.hpp"
#include "engine/scene/biome_blocks.hpp"

namespace engine::asset {
struct MeshAsset;
struct MaterialAsset;
} // namespace engine::asset
namespace engine::rhi {
class Device;
class PipelineCache;
class RenderGraph;
} // namespace engine::rhi

namespace engine::renderer {

namespace detail {
struct ComputeKernel;
}

// One part of a recipe's model.
struct BiomeArenaPart {
    const asset::MeshAsset*     mesh = nullptr;
    const asset::MaterialAsset* material = nullptr; // null: the passes' default
    glm::mat4                   local{1.0F};        // in the placement's frame
    // How it bends (scene::instanced_parts_wind of the recipe's model, with
    // its wind_scale); the default is still.
    FoliageWindDraw             wind{};
};

// What the arena needs of a recipe (parallel to Biome::recipes).
struct BiomeArenaRecipe {
    std::vector<BiomeArenaPart> parts;  // empty: not drawn
    std::uint64_t revision = 0;         // a change re-expands the recipe's jobs
    bool          cast_shadows = true;
    float         shadow_distance = 0.0F; // InstancedDraw::shadow_distance
    float         lod_bias = 0.0F;        // InstancedDraw::lod_bias
};

// Whether the arena draws a part with `material`: opaque and alpha-tested
// ones (alpha-blended and transmissive parts must be sorted back to front,
// so they are not drawn: an R14.4 follow-up). Leave the others out of
// BiomeArenaRecipe::parts.
[[nodiscard]] bool biome_arena_drawable(const asset::MaterialAsset* material);

class BiomeArena {
public:
    struct Config {
        std::uint32_t capacity_chunks = 512; // of scene::k_biome_chunk_instances records
    };
    struct Stats {
        std::uint64_t capacity = 0;  // records (part-instances)
        std::uint64_t used = 0;      // records expanded (drawn)
        std::uint32_t chunks = 0;    // held by entries
        std::uint32_t quarantined = 0; // freed, not reusable yet
        std::uint32_t entries = 0;   // expanded (job, part) pairs
        std::uint32_t expanding = 0; // staged this frame
        std::uint32_t waiting = 0;   // placed (job, part) pairs not expanded for want of free chunks
        std::uint64_t wind_records = 0; // bending records whose wind was evaluated this frame
        std::uint32_t wind_dropped = 0; // bending (recipe, part)s left still over the wind budget
    };

    [[nodiscard]] static std::expected<BiomeArena, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, Config config);

    BiomeArena();
    ~BiomeArena();
    BiomeArena(BiomeArena&&) noexcept;
    BiomeArena& operator=(BiomeArena&&) noexcept;
    BiomeArena(const BiomeArena&) = delete;
    BiomeArena& operator=(const BiomeArena&) = delete;

    [[nodiscard]] bool valid() const { return kernel_ != nullptr; }

    // Changes the capacity: every job is expanded anew into a new buffer (the
    // old one is kept until the frames in flight are done with it). Clamped
    // to max_chunks() (the whole arena is bound as one storage-buffer range),
    // with a warning once. When the allocation fails the capacity is 0 (so
    // the planner admits nothing to draw) and a later call with the same
    // size retries, every k_retry_frames calls.
    [[nodiscard]] std::expected<void, core::Error> set_capacity(std::uint32_t chunks);
    // The capacity of the buffer that exists (0 when none does).
    [[nodiscard]] std::uint32_t capacity_chunks() const { return config_.capacity_chunks; }
    // The most the device allows: the arena is one allocation bound as one
    // storage-buffer range (maxMemoryAllocationSize, maxStorageBufferRange).
    [[nodiscard]] std::uint32_t max_chunks() const { return max_chunks_; }
    // Why the last allocation failed ("" when the arena is as asked).
    [[nodiscard]] const std::string& error() const { return error_; }
    static constexpr std::uint32_t k_retry_frames = 30;
    // Tests: make the next allocations fail (as the device running out of
    // memory would).
    void simulate_allocation_failure(bool fail) { simulate_failure_ = fail; }

    // Once per frame, after `place.prepare()`: drops the records of jobs no
    // longer placed (or whose model or history slots changed), keys every
    // placed job and part's history slots in `lod` (after its begin_frame),
    // and stages the expansion of those not yet expanded. `salt` keys this
    // biome's slots apart from other owners'.
    [[nodiscard]] std::expected<void, core::Error> prepare(const BiomePlacePass& place,
                                                           std::span<const BiomeArenaRecipe> recipes,
                                                           std::uint64_t salt, LodSlots& lod);

    // After BiomePlacePass::add_to_graph (`pool`: its handle): records this
    // frame's expansions. Returns the arena's graph handle (invalid when
    // there is nothing to draw).
    rhi::ResourceHandle add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle pool,
                                     VkDeviceAddress pool_address, VkDeviceSize pool_bytes);

    // After add_to_graph (`arena`: its handle): the wind at every bending
    // record's root this frame (R14.2's field, foliage_wind_sample.slang
    // range_main), into this frame slot's InstanceWind array, one per arena
    // record. Every record of a part that bends is evaluated, culled or not
    // (two field samples each, at most foliage_wind_max_gpu_records, whole
    // parts in (recipe, part) order: a part past it gets no record and stays
    // still): the GBuffer and every shadow cascade then read the same array. Returns the
    // binding append_draws hands the lists (inactive: nothing bends, or no
    // wind this frame).
    [[nodiscard]] std::expected<GpuInstanceWind, core::Error>
    add_wind_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle arena, std::span<const BiomeArenaRecipe> recipes,
                      const FoliageWindInput& input);

    // Appends one GPU-sourced draw per (recipe, part) with records, to
    // `opaque` and (recipes that cast shadows) to `shadow`, and sets their
    // GPU source and wind (`wind`, from add_wind_to_graph). Call after
    // add_to_graph, with `arena` its handle, and after the lists' CPU
    // instances are complete.
    void append_draws(rhi::ResourceHandle arena, std::span<const BiomeArenaRecipe> recipes,
                      InstancedDrawList& opaque, InstancedDrawList* shadow,
                      const GpuInstanceWind& wind = {}) const;
    // The wind records add_wind_to_graph uploaded, one per bending (recipe,
    // part), in that order (tests).
    [[nodiscard]] const std::vector<FoliageWindDraw>& wind_records() const { return wind_records_; }
    [[nodiscard]] const FoliageWindPass& wind_pass() const { return wind_[ring_]; }
    // The most bending records evaluated a frame (whole parts, in (recipe,
    // part) order; the rest stay still). Tests lower it.
    void set_wind_budget(std::uint32_t records) { wind_budget_ = records; }

    [[nodiscard]] const Stats& stats() const { return stats_; }
    // The arena buffer (tests read it back).
    [[nodiscard]] const rhi::GpuBuffer& buffer() const { return arena_; }

    // One expanded job and part: its records' chunks (the first
    // scene::k_biome_chunk_instances records in chunks[0], and so on).
    struct Entry {
        std::uint64_t              signature = 0; // the job's, when expanded
        std::uint64_t              revision = 0;  // the recipe's
        LodSlots::Range            lod{};
        std::uint32_t              count = 0;
        std::vector<std::uint32_t> chunks;
    };
    struct EntryKey {
        scene::BiomeJobKey job;
        std::uint32_t      part = 0;
        friend auto operator<=>(const EntryKey&, const EntryKey&) = default;
    };
    [[nodiscard]] const std::map<EntryKey, Entry>& entries() const { return entries_; }

private:
    struct Stage {
        std::uint32_t src = 0;
        std::uint32_t dst = 0;
        std::uint32_t count = 0;
        std::uint32_t part = 0;
        std::uint32_t lod_base = 0;
        std::uint32_t lod_tag = 0;
        std::uint32_t pad0 = 0;
        std::uint32_t pad1 = 0;
    };
    struct Slot {
        InstanceBuffer        inputs; // parts | entries
        rhi::DescriptorBuffer set;
        std::vector<EntryKey> staged;
        std::uint32_t         entry_count = 0;
        VkDeviceAddress       parts = 0;
        VkDeviceSize          parts_bytes = 0;
        VkDeviceAddress       stages = 0;
        VkDeviceSize          stages_bytes = 0;
        bool                  recorded = false;
    };
    struct Retired {
        rhi::GpuBuffer buffer;
        std::uint32_t  frames = 0;
    };

    void release(const EntryKey& key, bool quarantine);
    void rollback(Slot& slot);
    void refresh_stats();
    [[nodiscard]] std::expected<void, core::Error> allocate(std::uint32_t chunks);

    const rhi::Device*                              device_ = nullptr;
    rhi::GpuAllocator*                              allocator_ = nullptr;
    std::unique_ptr<rhi::DescriptorBufferFunctions> db_fns_; // the descriptors point at it
    std::unique_ptr<detail::ComputeKernel>          kernel_;
    Config                                          config_{};
    std::uint32_t                                   max_chunks_ = 0;
    std::uint32_t                                   requested_ = 0; // the last set_capacity, clamped
    std::uint32_t                                   retry_in_ = 0;
    bool                                            warned_limit_ = false;
    bool                                            simulate_failure_ = false;
    std::string                                     error_;
    rhi::GpuBuffer                                  arena_;
    std::vector<Retired>                            retired_;
    std::array<Slot, biome_place_ring>              slots_;
    std::array<FoliageWindPass, biome_place_ring>   wind_; // per ring slot: its output is read in flight
    std::vector<FoliageWindDraw>                    wind_records_;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> wind_record_of_; // (recipe, part)
    std::uint32_t                                   wind_budget_ = foliage_wind_max_gpu_records;
    bool                                            warned_wind_budget_ = false;
    std::uint32_t                                   ring_ = 0;
    std::map<EntryKey, Entry>                       entries_;
    std::vector<std::uint32_t>                      free_chunks_;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> quarantine_; // (frames left, chunk)
    Stats                                           stats_{};
};

} // namespace engine::renderer
