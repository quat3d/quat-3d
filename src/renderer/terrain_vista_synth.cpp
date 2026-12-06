// TerrainVistaSynth (R27.1): schedules the vista jobs
// (terrain_vista_jobs.cpp) — worlds (the shared CPU solve, uploaded),
// erosion blocks and tile compositions — in request order under a per-frame
// texel budget.

#include "engine/renderer/terrain_vista_synth.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <functional>
#include <limits>
#include <utility>

#include "engine/core/async_lockstep.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "terrain_synth_layout.hpp"
#include "terrain_vista_jobs.hpp"
#include "terrain_vista_layout.hpp"

namespace engine::renderer {

namespace {

using namespace vista_detail;

constexpr int         kRetireFrames = 3; // outlive every frame in flight
// GPU block cache (eroded heights + water, 8 bytes a texel): a 3x3 window
// of 513² tiles needs 16 blocks of 705² (64 MB); 1025² tiles 16 of 1409².
constexpr std::size_t kBlockCacheBytes = 384ULL << 20U;
constexpr int         kComposesPerFrame = 2;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

template <typename T>
[[nodiscard]] bool ready(const std::future<T>& f) {
    return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

[[nodiscard]] bool same_block_shape(const terrain::TerrainParams& a, const terrain::TerrainParams& b) {
    return terrain::same_shape(a, b) && a.resolution == b.resolution &&
           a.tile_size_m == b.tile_size_m;
}

} // namespace

struct TerrainVistaSynth::State {
    Context ctx;
    std::uint64_t budget = default_cell_budget;
    std::uint64_t next_id = 1;
    std::uint64_t serial = 0;

    struct Request {
        std::uint64_t                            id = 0;
        terrain::TerrainParams                   params{};
        std::shared_ptr<WorldJob>                world;
        std::array<std::shared_ptr<BlockJob>, 4> blocks;
    };
    std::deque<Request>                     requests;
    std::vector<std::shared_ptr<WorldJob>>  worlds;
    std::vector<std::shared_ptr<BlockJob>>  blocks; // the cache (queued, running and ready)
    std::vector<std::unique_ptr<ComposeJob>> awaiting;
    std::vector<Result>                     failed;
    std::vector<std::pair<int, std::shared_ptr<void>>> retired;
    std::vector<std::pair<int, std::shared_ptr<BlockJob>>> scratch_release;
    // Builds of retired worlds, cancelled and left to finish: joined only
    // once ready, so the main thread never waits on a solve.
    std::vector<std::future<std::shared_ptr<const terrain::WorldMap>>> draining;

    [[nodiscard]] std::shared_ptr<WorldJob> world_for(const terrain::VistaParams& v);
    [[nodiscard]] std::shared_ptr<BlockJob> block_for(const terrain::TerrainParams& p,
                                                      const std::shared_ptr<WorldJob>& world,
                                                      glm::ivec2 centre);
    void advance_worlds();
    void evict_blocks();
    void fail_request(const Request& r, const std::string& why);
};

std::shared_ptr<WorldJob> TerrainVistaSynth::State::world_for(const terrain::VistaParams& v) {
    for (const auto& w : worlds) {
        if (terrain::same_world(w->params, v) && w->phase != WorldJob::Phase::failed) return w;
    }
    auto w = std::make_shared<WorldJob>();
    w->params = v;
    // The one solve of this world, shared with CPU tiles (the cache builds
    // it once; a CPU tile asking meanwhile waits for the same build).
    w->build = std::async(std::launch::async, [v, cancel = w->cancel] {
        return terrain::world_map_for(v, cancel.get());
    });
    worlds.push_back(w);
    return w;
}

std::shared_ptr<BlockJob> TerrainVistaSynth::State::block_for(const terrain::TerrainParams& p,
                                                               const std::shared_ptr<WorldJob>& world,
                                                               glm::ivec2 centre) {
    for (const auto& b : blocks) {
        if (b->world == world && b->centre == centre && same_block_shape(b->params, p) &&
            b->phase != BlockJob::Phase::failed) {
            return b;
        }
    }
    auto b = std::make_shared<BlockJob>();
    b->params = p;
    b->params.world_tile = glm::ivec2(0);
    b->world = world;
    b->centre = centre;
    b->layout = terrain::vista_block_layout(p.resolution);
    b->steps = p.grid.iterations;
    if (b->steps > 0 && p.grid.relax_cycles > 0) { // as terrain::relax_talus
        const float cell = p.tile_size_m / static_cast<float>(b->layout.tile_resolution - 1);
        b->pyramid = terrain::talus_pyramid(b->layout.block_resolution, cell, p.grid.talus);
        b->talus = terrain::talus_schedule(b->pyramid, p.grid.relax_cycles);
    }
    blocks.push_back(b);
    return b;
}

void TerrainVistaSynth::State::fail_request(const Request& r, const std::string& why) {
    std::fprintf(stderr, "[terrain] vista GPU tile (%d,%d) failed: %s\n", r.params.world_tile.x,
                 r.params.world_tile.y, why.c_str());
    Result res;
    res.id = r.id;
    res.tile = r.params.world_tile;
    failed.push_back(std::move(res));
}

void TerrainVistaSynth::State::advance_worlds() {
    for (const auto& w : worlds) {
        if (w->phase != WorldJob::Phase::building ||
            !core::async_result_ready(w->build, w->build_polls)) {
            continue;
        }
        w->map = w->build.get();
        if (!w->map || !w->upload_map(ctx)) w->phase = WorldJob::Phase::failed;
    }
}

void TerrainVistaSynth::State::evict_blocks() {
    // Blocks never started that no request holds any more (cancelled): drop
    // them, so their world can retire too.
    std::erase_if(blocks, [](const std::shared_ptr<BlockJob>& b) {
        return b->phase == BlockJob::Phase::queued && b.use_count() == 1;
    });
    std::size_t bytes = 0;
    for (const auto& b : blocks) bytes += b->texels() * 2 * sizeof(float);
    if (bytes <= kBlockCacheBytes) return;
    // Oldest first, only blocks no request holds (use_count: the cache only).
    std::vector<std::shared_ptr<BlockJob>> order = blocks;
    std::sort(order.begin(), order.end(),
              [](const auto& a, const auto& b) { return a->last_used < b->last_used; });
    for (const auto& b : order) {
        if (bytes <= kBlockCacheBytes) break;
        if (b.use_count() > 2 || b->phase == BlockJob::Phase::running) continue; // `order` + cache
        bytes -= b->texels() * 2 * sizeof(float);
        std::erase(blocks, b);
        retired.emplace_back(kRetireFrames, b);
    }
}

TerrainVistaSynth::TerrainVistaSynth() = default;
TerrainVistaSynth::~TerrainVistaSynth() = default;
TerrainVistaSynth::TerrainVistaSynth(TerrainVistaSynth&&) noexcept = default;
TerrainVistaSynth& TerrainVistaSynth::operator=(TerrainVistaSynth&&) noexcept = default;

std::expected<TerrainVistaSynth, core::Error>
TerrainVistaSynth::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                          rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    TerrainVistaSynth out;
    out.state_ = std::make_unique<State>();
    Context& ctx = out.state_->ctx;
    ctx.device = &device;
    ctx.allocator = &allocator;
    ctx.max_storage_range = device.properties().limits.maxStorageBufferRange;
    ctx.fns = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!ctx.fns.valid()) return fail("terrain vista: descriptor buffer functions unavailable");
    using namespace terrain_vista;
    // The block and compose kernels port vista_synth.cpp operation for
    // operation (built with -ffp-contract=off), so they load without
    // contraction too: a driver fusing their multiplies into adds (the NVIDIA
    // L4 does) put the base field 2.2 cm off the CPU reference (#392).
    // terrain_synth.spv stays as TerrainSynthPass loads it (one module per
    // cache): erosion is held to the CPU by tolerance, not bit for bit.
    const auto kernels = [&](KernelSet& set, const char* file, auto resources, auto entries,
                             std::uint32_t push, bool strict) -> std::expected<void, core::Error> {
        auto s = create_kernel_set(device, ctx.fns, cache, cooked_shader_dir + "/" + file,
                                   resources, entries, push, strict);
        if (!s) return std::unexpected(s.error());
        set = std::move(*s);
        return {};
    };
    if (auto r = kernels(ctx.block, "terrain_vista_block.spv", std::span(kBlockResources),
                         std::span(kBlockEntries), sizeof(BlockPush), true);
        !r) {
        return std::unexpected(r.error());
    }
    constexpr std::array<const char*, 1> compose_entries{"vista_compose"};
    if (auto r = kernels(ctx.compose, "terrain_vista_compose.spv", std::span(kComposeResources),
                         std::span(compose_entries), 0, true);
        !r) {
        return std::unexpected(r.error());
    }
    if (auto r = kernels(ctx.synth, "terrain_synth.spv", std::span(terrain_synth::kResources),
                         std::span(terrain_synth::kEntries), sizeof(terrain_synth::SynthPush),
                         false);
        !r) {
        return std::unexpected(r.error());
    }
    return out;
}

bool TerrainVistaSynth::supports(const terrain::TerrainParams& params) const {
    if (!state_ || params.synthesis != terrain::Synthesis::vista) return false;
    if (params.resolution < 17 || !(params.tile_size_m > 0.0F)) return false;
    if (!terrain::grid_erosion_within_limits(params)) return false;
    const std::uint64_t block = terrain::vista_block_layout(params.resolution).block_resolution;
    return block * block * 4 * sizeof(float) <= state_->ctx.max_storage_range;
}

std::uint64_t TerrainVistaSynth::enqueue(const terrain::TerrainParams& params) {
    if (!supports(params)) return 0;
    State& s = *state_;
    State::Request r;
    r.id = s.next_id++;
    r.params = params;
    r.world = s.world_for(params.vista);
    for (std::size_t b = 0; b < 4; ++b) {
        const glm::ivec2 corner(static_cast<std::int32_t>(b & 1U), static_cast<std::int32_t>(b >> 1U));
        r.blocks[b] = s.block_for(params, r.world, terrain::vista_block_centre(params, corner));
    }
    const std::uint64_t id = r.id;
    s.requests.push_back(std::move(r));
    return id;
}

void TerrainVistaSynth::cancel(std::uint64_t id) {
    if (!state_) return;
    std::erase_if(state_->requests, [id](const State::Request& r) { return r.id == id; });
}

void TerrainVistaSynth::tick() {
    if (!state_) return;
    State& s = *state_;
    for (auto it = s.retired.begin(); it != s.retired.end();) {
        it = --it->first <= 0 ? s.retired.erase(it) : it + 1;
    }
    for (auto it = s.scratch_release.begin(); it != s.scratch_release.end();) {
        if (--it->first <= 0) {
            it->second->release_scratch();
            it = s.scratch_release.erase(it);
        } else {
            ++it;
        }
    }
    std::erase_if(s.draining, [](const auto& f) { return ready(f); });
    s.advance_worlds();
    s.evict_blocks();
    // Worlds no request needs any more go once the frames are done.
    std::erase_if(s.worlds, [&](const std::shared_ptr<WorldJob>& w) {
        const bool needed = std::ranges::any_of(s.requests, [&](const State::Request& r) {
            return r.world == w;
        }) || std::ranges::any_of(s.blocks, [&](const auto& b) { return b->world == w; });
        if (needed) return false;
        if (w->build.valid()) {
            w->cancel->store(true, std::memory_order_relaxed);
            s.draining.push_back(std::move(w->build));
        }
        s.retired.emplace_back(kRetireFrames, w);
        return true;
    });
}

std::size_t TerrainVistaSynth::cached_blocks() const { return state_ ? state_->blocks.size() : 0; }

void TerrainVistaSynth::set_cell_budget(std::uint64_t cells_per_frame) {
    if (state_) state_->budget = cells_per_frame;
}

bool TerrainVistaSynth::idle() const {
    return !state_ || (state_->requests.empty() && state_->awaiting.empty() && state_->failed.empty());
}

std::expected<void, core::Error> TerrainVistaSynth::add_to_graph(rhi::RenderGraph& graph) {
    if (!state_) return fail("terrain vista: not created");
    State& s = *state_;
    const Context* ctx = &s.ctx;
    std::vector<std::function<void(VkCommandBuffer)>> work;
    std::vector<Touch> touched;
    std::uint64_t spent = 0;
    const auto room = [&] { return s.budget == 0 || spent < s.budget; };

    // Worlds: the staging copy of finished maps.
    for (const auto& w : s.worlds) {
        if (w->phase == WorldJob::Phase::ready && w->world_pending) {
            work.emplace_back([w](VkCommandBuffer cmd) { w->record_map_upload(cmd); });
            w->world_pending = false;
        }
    }

    // Requests in order: their blocks, then the composition.
    int composed = 0;
    for (auto it = s.requests.begin(); it != s.requests.end();) {
        State::Request& r = *it;
        if (r.world->phase == WorldJob::Phase::failed) {
            s.fail_request(r, "the world pass failed");
            it = s.requests.erase(it);
            continue;
        }
        if (r.world->phase != WorldJob::Phase::ready) {
            ++it;
            continue;
        }
        bool all_ready = true;
        bool any_failed = false;
        for (const auto& b : r.blocks) {
            b->last_used = ++s.serial;
            if (b->phase == BlockJob::Phase::queued && room()) {
                if (auto started = b->start(*ctx); !started) {
                    b->phase = BlockJob::Phase::failed;
                    std::fprintf(stderr, "[terrain] vista block failed: %s\n",
                                 started.error().message.c_str());
                }
            }
            if (b->phase == BlockJob::Phase::running && room()) {
                const std::uint32_t units = b->units();
                const std::uint32_t first = b->next_unit;
                std::uint32_t count = units - first;
                if (s.budget > 0) {
                    std::uint64_t cost = b->cost(first);
                    count = 1;
                    while (first + count < units && spent + cost + b->cost(first + count) <= s.budget) {
                        cost += b->cost(first + count);
                        ++count;
                    }
                    spent += cost;
                }
                work.emplace_back([b, ctx, first, count](VkCommandBuffer cmd) {
                    b->record(*ctx, cmd, first, count);
                });
                b->touches(touched);
                b->next_unit += count;
                if (b->next_unit >= units) {
                    b->phase = BlockJob::Phase::ready;
                    s.scratch_release.emplace_back(kRetireFrames, b);
                }
            }
            any_failed = any_failed || b->phase == BlockJob::Phase::failed;
            all_ready = all_ready && b->phase == BlockJob::Phase::ready;
        }
        if (any_failed) {
            s.fail_request(r, "an erosion block could not be built");
            it = s.requests.erase(it);
            continue;
        }
        if (!all_ready || composed >= kComposesPerFrame) {
            ++it;
            continue;
        }
        auto job = std::make_unique<ComposeJob>();
        job->id = r.id;
        job->params = r.params;
        job->world = r.world;
        job->blocks = r.blocks;
        if (auto started = job->start(*ctx); !started) {
            s.fail_request(r, started.error().message);
            it = s.requests.erase(it);
            continue;
        }
        ComposeJob* raw = job.get();
        work.emplace_back([raw, ctx](VkCommandBuffer cmd) { raw->record(*ctx, cmd); });
        raw->touches(touched);
        s.awaiting.push_back(std::move(job));
        ++composed;
        it = s.requests.erase(it);
    }
    if (work.empty()) return {};

    // One compute pass; buffers written by earlier frames' slices are
    // imported with their last access so the graph's first barrier waits.
    constexpr VkPipelineStageFlags2 prior_stage =
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    constexpr VkAccessFlags2 prior_access =
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;
    auto pass = graph.add_pass("terrain_vista", rhi::PassType::compute);
    std::vector<VkBuffer> seen;
    for (const Touch& t : touched) {
        if (t.buffer == VK_NULL_HANDLE || std::ranges::find(seen, t.buffer) != seen.end()) continue;
        seen.push_back(t.buffer);
        const rhi::ResourceHandle h =
            graph.import_buffer("terrain_vista_buffer", t.buffer, t.bytes, prior_stage, prior_access);
        if (t.written) {
            pass.writes(h, rhi::ResourceUsage::buffer_write_compute);
        } else {
            pass.reads(h, rhi::ResourceUsage::buffer_read_compute);
        }
    }
    pass.execute([recorded = std::move(work)](rhi::PassContext& pc) {
        for (const auto& f : recorded) f(pc.cmd());
    });
    return {};
}

std::vector<TerrainVistaSynth::Result> TerrainVistaSynth::collect() {
    std::vector<Result> results;
    if (!state_) return results;
    State& s = *state_;
    for (Result& r : s.failed) results.push_back(std::move(r));
    s.failed.clear();
    for (auto it = s.awaiting.begin(); it != s.awaiting.end();) {
        ComposeJob& job = **it;
        if (vkGetEventStatus(job.device, job.done) != VK_EVENT_SET) {
            ++it;
            continue;
        }
        Result r;
        r.id = job.id;
        r.tile = job.params.world_tile;
        if (auto inv = job.readback.invalidate_mapped(); inv) {
            const std::size_t n = job.texels();
            terrain::Heightmap& map = r.heights;
            map.resolution = job.res();
            map.tile_size_m = job.params.tile_size_m;
            map.heights.resize(n);
            std::memcpy(map.heights.data(), job.readback.mapped(), n * sizeof(float));
            map.fields.resolution = job.res();
            map.fields.texels.resize(n * 4);
            std::memcpy(map.fields.texels.data(),
                        static_cast<const char*>(job.readback.mapped()) + n * sizeof(float),
                        n * 4 * sizeof(std::uint16_t));
            map.min_height = std::numeric_limits<float>::max();
            map.max_height = std::numeric_limits<float>::lowest();
            for (const float v : map.heights) {
                map.min_height = std::min(map.min_height, v);
                map.max_height = std::max(map.max_height, v);
            }
            r.image = std::move(job.image);
            r.fields = std::move(job.fields_image);
        }
        results.push_back(std::move(r));
        s.retired.emplace_back(kRetireFrames, std::shared_ptr<ComposeJob>(std::move(*it)));
        it = s.awaiting.erase(it);
    }
    return results;
}

} // namespace engine::renderer
