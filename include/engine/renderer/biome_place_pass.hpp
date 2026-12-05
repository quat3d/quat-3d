#pragma once

// BiomePlacePass — GPU biome placement (ROADMAP R14.4; scene/biome.hpp).
//
// Places the `biome` recipes' instances on the resident terrain tiles, block
// by block around the camera (scene/biome_blocks.hpp: residency, order and
// the instance budget), with assets/shaders/biome_place.slang, which matches
// the CPU reference (scene/biome_place.hpp) bit for bit. Placement per block
// within a camera range follows van Muijden, "GPU-Based Procedural
// Placement in Horizon Zero Dawn", GDC 2017.
//
// What prepare() stages is committed only once the pass's commands are
// recorded: a frame that is prepared but never recorded (no add_to_graph, or
// its graph not executed) is rolled back at the next prepare(), so no count
// is read from a buffer that was never written and no job is placed in
// chunks that were never filled.
//
// A (block, recipe) job goes through two dispatches a few frames apart:
//   1. count: how many candidates of each 256-cell segment are placed, into a
//      host-visible buffer of this frame's ring slot;
//   2. when the ring comes back to that slot (biome_place_ring frames later,
//      more than the frames in flight, so the GPU is done and nothing waits),
//      the CPU sums the counts, the planner admits the job under the budget,
//      the pass takes chunks for it from the pool, and a write dispatch
//      places the instances there in lattice order (an exclusive scan per
//      segment plus the CPU's prefix of the segment counts).
// So a block appears biome_place_ring frames after it is counted, and the
// work is spread over frames: at most `cells_per_frame` lattice cells (each
// weighted by the competitor cells it reads) are dispatched per frame, at
// least one job.
//
// Memory: the pool is `budget_chunks` chunks of scene::k_biome_chunk_instances
// instances of 32 bytes (position + scale, rotation): 64 MiB by default,
// allocated once. Chunks a job frees are quarantined for biome_place_ring
// frames before reuse, so no in-flight frame reads a chunk being rewritten.
// When the admitted jobs need more than the budget, the planner drops the
// farthest blocks and lowest-priority recipes first, and warns once.
//
// Up to biome_place_max_tiles resident tiles are read (the nearest; tiles
// beyond leave their candidates unplaced until they are among them).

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
#include "engine/renderer/instance_buffer.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_blocks.hpp"

namespace engine::rhi {
class Device;
class PipelineCache;
class RenderGraph;
struct TransferContext;
} // namespace engine::rhi

namespace engine::renderer {

namespace detail {
struct ComputeKernel;
}

inline constexpr std::uint32_t biome_place_max_tiles = 32; // biome_place.slang k_max_tiles
inline constexpr std::uint32_t biome_place_ring = 3;       // per-frame slots (> frames in flight)
inline constexpr std::uint32_t biome_place_segment = 256;  // cells per workgroup

// One resident tile as the pass reads it (renderer::TerrainHeightTile plus its
// erosion fields).
struct BiomePlaceTile {
    VkImageView   heights = VK_NULL_HANDLE; // R32F, SHADER_READ_ONLY_OPTIMAL
    VkImageView   fields = VK_NULL_HANDLE;  // RGBA16 UNORM on vista tiles, else null
    glm::vec3     origin{0.0F};             // world: texel (0, 0), y = the anchor height
    float         size_m = 0.0F;
    std::uint32_t resolution = 0;
    std::uint64_t revision = 0;
};

// One instance in the pool (32 bytes): biome_place.slang writes two float4.
struct BiomeInstanceGpu {
    glm::vec3 position{0.0F};
    float     scale = 1.0F;
    glm::vec4 rotation{0.0F, 0.0F, 0.0F, 1.0F}; // (x, y, z, w)
};
static_assert(sizeof(BiomeInstanceGpu) == 32);

// A job whose instances are in the pool: `count` instances, the first
// k_biome_chunk_instances in chunks[0], and so on.
struct BiomePlacedJob {
    std::uint64_t              signature = 0;
    std::uint32_t              count = 0;
    std::vector<std::uint32_t> chunks;
};

class BiomePlacePass {
public:
    struct Config {
        std::uint32_t budget_chunks = 2048;          // 64 MiB of instances
        std::uint64_t cells_per_frame = 1ULL << 22U; // lattice cells x (1 + competitor cells)
    };
    struct Stats {
        std::uint32_t jobs = 0;      // resident (block, recipe) jobs
        std::uint32_t placed = 0;    // jobs whose instances are in the pool
        std::uint32_t dropped = 0;   // over the budget
        std::uint32_t instances = 0; // in the pool
        std::uint32_t chunks = 0;    // taken (admitted)
        std::uint32_t counting = 0;  // dispatched this frame
        std::uint32_t writing = 0;
    };

    [[nodiscard]] static std::expected<BiomePlacePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const rhi::TransferContext& transfer, const std::string& cooked_shader_dir, Config config);
    [[nodiscard]] static std::expected<BiomePlacePass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const rhi::TransferContext& transfer, const std::string& cooked_shader_dir) {
        return create(device, allocator, cache, transfer, cooked_shader_dir, Config{});
    }

    BiomePlacePass();
    ~BiomePlacePass();
    BiomePlacePass(BiomePlacePass&&) noexcept;
    BiomePlacePass& operator=(BiomePlacePass&&) noexcept;
    BiomePlacePass(const BiomePlacePass&) = delete;
    BiomePlacePass& operator=(const BiomePlacePass&) = delete;

    [[nodiscard]] bool valid() const { return count_kernel_ != nullptr; }

    // Once per frame, after this frame slot's fence wait and before
    // add_to_graph: reads back the counts dispatched biome_place_ring frames
    // ago, plans the blocks around `camera`, frees the chunks of jobs that
    // left, and stages this frame's count and write dispatches. `biome` null
    // (no biome in the scene) empties the pool. `generation` changes whenever
    // the biome's content does.
    // `recipe_parts[i]` is the part count of recipe i's drawn model: the
    // planner charges a job's chunks times it against the draw arena's
    // budget (set_arena_budget; BiomeArena).
    [[nodiscard]] std::expected<void, core::Error> prepare(const scene::Biome* biome, std::uint64_t generation,
                                                           const glm::vec3& camera,
                                                           std::span<const BiomePlaceTile> tiles,
                                                           std::span<const std::uint32_t> recipe_parts = {});

    // Records this frame's dispatches (nothing when there are none) and
    // returns the pool as a graph resource, for the passes reading it later
    // in the frame (BiomeArena's expansion): written here, so they follow.
    rhi::ResourceHandle add_to_graph(rhi::RenderGraph& graph);

    // The draw arena's budget in chunks (BiomeArena), from the next prepare.
    void set_arena_budget(std::uint32_t chunks) { planner_.set_arena_budget(chunks); }

    // The pool and the jobs placed in it (BiomeArena draws them).
    [[nodiscard]] const rhi::GpuBuffer& instances() const { return pool_; }
    [[nodiscard]] const std::map<scene::BiomeJobKey, BiomePlacedJob>& placed() const { return placed_; }
    [[nodiscard]] const scene::BiomeBlockPlanner& planner() const { return planner_; }
    [[nodiscard]] const Stats& stats() const { return stats_; }

private:
    struct Dispatch {
        scene::BiomeJobKey key;
        std::uint64_t      signature = 0;
        std::uint32_t      job = 0;      // index into the slot's job array
        std::uint32_t      segments = 0;
        std::uint32_t      segment_base = 0; // into the slot's counts (count) or offsets (write)
    };
    struct Slot {
        InstanceBuffer           inputs;  // recipes | tiles | jobs | offsets | chunk table
        rhi::GpuBuffer           counts;  // host-visible, per segment of the count dispatches
        rhi::DescriptorBuffer    count_set;
        rhi::DescriptorBuffer    write_set;
        std::vector<Dispatch>    counting;
        std::vector<Dispatch>    writing;
        std::uint32_t            seed = 0;
        std::uint32_t            recipe_count = 0;
        std::uint32_t            tile_count = 0;
        // Set when the dispatches were recorded (the pass's execute ran):
        // only then is the staged state committed (rollback() otherwise).
        bool                     recorded = false;
    };

    [[nodiscard]] std::expected<void, core::Error> read_counts(Slot& slot);
    void release(const scene::BiomeJobKey& key);
    // Undoes what a frame staged but never recorded (prepare without
    // add_to_graph, or a graph that was not executed): its counts were never
    // written and its chunks never filled.
    void rollback(Slot& slot);
    [[nodiscard]] std::expected<void, core::Error> stage(Slot& slot, const scene::Biome& biome,
                                                         std::span<const BiomePlaceTile> tiles);

    const rhi::Device*          device_ = nullptr;
    rhi::GpuAllocator*          allocator_ = nullptr;
    // Heap-held: the descriptor buffers keep a pointer to it across moves.
    std::unique_ptr<rhi::DescriptorBufferFunctions> db_fns_;
    std::unique_ptr<detail::ComputeKernel> count_kernel_;
    std::unique_ptr<detail::ComputeKernel> write_kernel_;
    Config                      config_{};
    rhi::GpuImage               dummy_height_;
    rhi::ImageView              dummy_height_view_;
    rhi::GpuImage               dummy_fields_;
    rhi::ImageView              dummy_fields_view_;
    rhi::GpuBuffer              pool_;
    std::array<Slot, biome_place_ring> slots_;
    std::uint32_t               ring_ = 0;
    scene::BiomeBlockPlanner    planner_;
    // Segment counts of counted jobs, for their signature.
    struct Counted {
        std::uint64_t              signature = 0;
        std::vector<std::uint32_t> segments;
    };
    std::map<scene::BiomeJobKey, Counted>        counted_;
    std::map<scene::BiomeJobKey, std::uint64_t>  in_flight_; // counting, signature
    std::map<scene::BiomeJobKey, BiomePlacedJob> placed_;
    std::vector<std::uint32_t>                   free_chunks_;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> quarantine_; // (frames left, chunk)
    Stats                                        stats_{};
};

} // namespace engine::renderer
