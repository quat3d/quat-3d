#include "engine/renderer/terrain_gpu_tiles.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

#include "engine/core/async_lockstep.hpp"
#include "engine/core/log.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/driver_info.hpp"
#include "engine/terrain/edits.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"

namespace engine::renderer {

bool same_vista_shape(const terrain::TerrainParams& a, const terrain::TerrainParams& b) {
    // The shape depends on the world map only through its size and resolution,
    // which VistaParams carries (an empty map reads as no world to both).
    const terrain::WorldMap no_world;
    return terrain::vista_shape(a, no_world) == terrain::vista_shape(b, no_world) &&
           a.seed == b.seed && a.vista == b.vista;
}

terrain::TerrainParams vista_probe_params(const terrain::TerrainParams& params) {
    terrain::TerrainParams probe = params;
    // The tile whose centre is on the world's edge, towards negative x and z.
    const float tiles_to_edge = params.vista.world_size_m / (2.0F * std::max(params.tile_size_m, 1.0F));
    const auto  edge = static_cast<std::int32_t>(std::lround(std::max(tiles_to_edge, 1.0F)));
    probe.world_tile = {-edge, -edge};
    // The base (no erosion, no relaxation): the part the vista kernels
    // reproduce exactly by design; the eroded tile only tracks the CPU.
    probe.grid.iterations = 0;
    probe.grid.relax_cycles = 0;
    return probe;
}

std::expected<std::unique_ptr<GpuTileSource>, core::Error>
GpuTileSource::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                      rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    auto synth = TerrainSynthPass::create(device, allocator, cache, cooked_shader_dir);
    if (!synth) return std::unexpected(synth.error());
    auto out = std::make_unique<GpuTileSource>(Key{});
    out->synth_ = std::move(*synth);
    if (rhi::query_driver_info(device.physical_device()).driver_id == VK_DRIVER_ID_MOLTENVK) {
        out->gpu_edits_enabled_ = false;
        core::log(core::LogLevel::info, "terrain",
                  "terrain edits run on the CPU: MoltenVK compiles Metal with fast-math, which "
                  "does not reproduce the CPU reference exactly");
    }
    // R27.1 vista tiles; without them vista terrain generates on the CPU.
    if (auto vista = TerrainVistaSynth::create(device, allocator, cache, cooked_shader_dir); vista) {
        out->vista_ = std::move(*vista);
    } else {
        std::fprintf(stderr, "[terrain] vista GPU synthesis unavailable (%s); vista tiles "
                             "generate on the CPU\n",
                     vista.error().message.c_str());
    }
    return out;
}

GpuTileSource::~GpuTileSource() {
    // Never leave a consumer waiting on a future nobody will fulfil.
    abandon();
    // abandon() cancelled the CPU fallbacks, so cpu_fallbacks_' destructor
    // joins workers that are already stopping.
}

void GpuTileSource::abandon() {
    reset_vista_check(); // re-checked by the next vista request
    for (auto& [id, pending] : pending_) {
        if ((id & vista_id_bit) != 0) {
            vista_.cancel(id & ~vista_id_bit);
        } else {
            synth_.cancel(id);
        }
        pending.promise.set_value(terrain::Heightmap{});
    }
    pending_.clear();
    // Tiles regenerating on the CPU are given up too: their futures resolve
    // invalid as soon as the workers reach a cancellation check (#78).
    cpu_fallbacks_.cancel_all();
}

bool GpuTileSource::supports(const terrain::TerrainParams& params) const {
    return synth_.supports(params) || vista_.supports(params);
}

void GpuTileSource::set_edits(std::span<const terrain::TerrainStamp> stamps,
                              std::uint64_t revision) {
    // Without GPU edits the tiles arrive unedited (revision 0) and the CPU
    // applies the edits on delivery.
    if (!synth_.edits_supported() || !gpu_edits_enabled_) return;
    edits_.assign(stamps.begin(), stamps.end());
    edit_revision_ = revision;
}

std::future<terrain::Heightmap> GpuTileSource::generate(const terrain::TerrainParams& params,
                                                        terrain::CancelToken cancel) {
    // R27.1 vista tiles: no GPU edits; EditSync::prepare_tile applies the
    // stamps on the CPU when the tile lands (its edit_revision is 0).
    if (vista_.supports(params)) {
        // Shown inexact on this device: the CPU generates every vista tile.
        if (vista_check_ == VistaCheck::inexact) {
            return terrain::generate_async(params, std::move(cancel));
        }
        // Unchecked, or exact for another shape: probe this one first. A
        // request arriving during a probe of another shape is probed when
        // that one concludes (conclude_vista_check), and deliver() never
        // releases a tile whose shape the verdict does not cover.
        if (vista_check_ == VistaCheck::unchecked ||
            (vista_check_ == VistaCheck::exact && !vista_shape_verified(params))) {
            start_vista_check(params);
        }
        const std::uint64_t vista_id = vista_.enqueue(params);
        if (vista_id != 0) {
            const std::uint64_t id = vista_id | vista_id_bit;
            Pending& p = pending_[id];
            p.params = params;
            p.cancel = std::move(cancel);
            return p.promise.get_future();
        }
    }
    // The stamps that reach this tile, in order (G19.1).
    TerrainSynthPass::EditRequest edits;
    edits.revision = edit_revision_;
    std::vector<terrain::TerrainStamp> reach;
    if (!edits_.empty() && params.resolution >= 2) {
        const terrain::TileFrame frame{params.world_tile, params.resolution, params.tile_size_m};
        const terrain::EditRect bounds = frame.bounds();
        for (const terrain::TerrainStamp& st : edits_) {
            if (terrain::stamp_bounds(st).overlaps(bounds)) reach.push_back(st);
        }
        edits.packed = terrain::pack_stamps(reach);
    }
    const std::uint64_t id = synth_.enqueue(params, std::move(edits));
    if (id == 0) return terrain::generate_async(params, std::move(cancel)); // unsupported: CPU
    Pending& p = pending_[id];
    p.params = params;
    p.cancel = std::move(cancel);
    p.stamps = std::move(reach);
    return p.promise.get_future();
}

void GpuTileSource::tick() {
    // Requests their owner dropped (a replaced streamer, a superseded tile):
    // free the synthesis queue for the tiles that are still wanted.
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (it->second.cancel && it->second.cancel->load(std::memory_order_relaxed)) {
            if ((it->first & vista_id_bit) != 0) {
                vista_.cancel(it->first & ~vista_id_bit);
            } else {
                synth_.cancel(it->first);
            }
            it->second.promise.set_value(terrain::Heightmap{});
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }
    for (TerrainSynthPass::Result& result : synth_.collect()) deliver(std::move(result));
    for (TerrainVistaSynth::Result& result : vista_.collect()) deliver(std::move(result));
    advance_vista_check();
    for (auto it = parked_.begin(); it != parked_.end();) {
        it = --it->second.frames_left <= 0 ? parked_.erase(it) : std::next(it);
    }
    cpu_fallbacks_.reap();
    synth_.tick();
    vista_.tick();
}

void GpuTileSource::add_to_graph(rhi::RenderGraph& graph) {
    if (vista_.valid()) {
        if (auto r = vista_.add_to_graph(graph); !r) {
            std::fprintf(stderr, "[terrain] vista GPU synthesis failed: %s\n",
                         r.error().message.c_str());
        }
    }
    if (auto r = synth_.add_to_graph(graph); !r) {
        // Only an uncreated pass fails here; hand everything to the CPU.
        std::fprintf(stderr, "[terrain] GPU synthesis failed: %s\n", r.error().message.c_str());
        std::vector<std::uint64_t> ids;
        for (const auto& [id, p] : pending_) ids.push_back(id);
        for (const std::uint64_t id : ids) fall_back_to_cpu(id);
    }
}

void GpuTileSource::deliver(TerrainSynthPass::Result result) {
    if (!result.heights.valid() || result.image.handle() == VK_NULL_HANDLE) {
        std::fprintf(stderr,
                     "[terrain] GPU synthesis of tile (%d,%d) failed; generating on the CPU\n",
                     result.tile.x, result.tile.y);
        fall_back_to_cpu(result.id);
        return;
    }
    const auto it = pending_.find(result.id);
    if (it == pending_.end()) return;
    if (verify_edits(result, it->second)) {
        result.heights.gpu_tile = result.id;
        parked_.emplace(result.id,
                        Parked{std::move(result.image), std::move(result.paint), {},
                               unclaimed_frames});
    } // else: the CPU's heights and paint upload instead of the GPU's images
    it->second.promise.set_value(std::move(result.heights));
    pending_.erase(it);
}

void GpuTileSource::deliver(TerrainVistaSynth::Result result) {
    if (vista_check_ == VistaCheck::probing) {
        if (result.id == vista_probe_id_) {
            vista_probe_gpu_ = std::move(result.heights); // invalid when the job failed
        } else {
            held_vista_.push_back(std::move(result));
        }
        return;
    }
    const std::uint64_t id = result.id | vista_id_bit;
    if (vista_check_ == VistaCheck::inexact) {
        fall_back_to_cpu(id);
        return;
    }
    const auto it = pending_.find(id);
    if (it == pending_.end()) return; // cancelled
    // Exact, but for another shape (#474 review): probe this one and hold
    // the tile until that verdict; one that cannot be checked is the CPU's.
    if (!vista_shape_verified(it->second.params)) {
        start_vista_check(it->second.params);
        if (vista_check_ == VistaCheck::probing) {
            held_vista_.push_back(std::move(result));
        } else {
            fall_back_to_cpu(id);
        }
        return;
    }
    if (!result.heights.valid() || result.image.handle() == VK_NULL_HANDLE) {
        std::fprintf(stderr,
                     "[terrain] vista GPU synthesis of tile (%d,%d) failed; generating on the CPU\n",
                     result.tile.x, result.tile.y);
        fall_back_to_cpu(id);
        return;
    }
    result.heights.gpu_tile = id;
    parked_.emplace(id, Parked{std::move(result.image), {}, std::move(result.fields), unclaimed_frames});
    it->second.promise.set_value(std::move(result.heights));
    pending_.erase(it);
}

bool GpuTileSource::verify_edits(TerrainSynthPass::Result& result, const Pending& pending) {
    terrain::Heightmap& gpu = result.heights;
    if (gpu.base_heights.empty()) return true; // no stamps reached the tile
    if (gpu_edits_enabled_ && verified_texels_ >= edit_check_texels) return true;
    terrain::Heightmap cpu;
    cpu.resolution = gpu.resolution;
    cpu.tile_size_m = gpu.tile_size_m;
    cpu.heights = gpu.base_heights;
    const terrain::TileFrame frame{result.tile, gpu.resolution, gpu.tile_size_m};
    (void)terrain::apply_edits(cpu, frame, pending.stamps);
    const auto take_cpu = [&] {
        gpu.heights = std::move(cpu.heights);
        gpu.paint = std::move(cpu.paint);
        gpu.edit_cells = std::move(cpu.edit_cells);
        gpu.min_height = cpu.min_height;
        gpu.max_height = cpu.max_height;
        return false; // the GPU's images are not adopted
    };
    // Already shown inexact: whatever was in flight takes the CPU result.
    if (!gpu_edits_enabled_) return take_cpu();

    std::size_t differing = 0;
    std::size_t edited = 0;
    const bool comparable =
        cpu.heights.size() == gpu.heights.size() && cpu.paint.size() == gpu.paint.size();
    for (std::size_t i = 0; comparable && i < cpu.heights.size(); ++i) {
        if (std::memcmp(&cpu.heights[i], &gpu.heights[i], sizeof(float)) != 0 ||
            cpu.paint[i] != gpu.paint[i]) {
            ++differing;
        }
        if (cpu.heights[i] != gpu.base_heights[i] || cpu.paint[i] != terrain::paint_default_texel) {
            ++edited;
        }
    }
    if (comparable && differing == 0) {
        verified_texels_ += edited;
        return true;
    }
    core::log(core::LogLevel::warn, "terrain",
              "GPU terrain edits differ from the CPU reference on this device ({} texels of tile "
              "({},{})); edits run on the CPU from now on",
              differing, result.tile.x, result.tile.y);
    gpu_edits_enabled_ = false;
    edits_.clear();
    edit_revision_ = 0;
    return take_cpu();
}

bool GpuTileSource::vista_shape_verified(const terrain::TerrainParams& params) const {
    return std::any_of(
        vista_verified_.begin(), vista_verified_.end(),
        [&](const terrain::TerrainParams& v) { return same_vista_shape(v, params); });
}

void GpuTileSource::start_vista_check(const terrain::TerrainParams& params) {
    const terrain::TerrainParams probe = vista_probe_params(params);
    vista_probe_id_ = vista_.enqueue(probe);
    if (vista_probe_id_ == 0) return; // unsupported after all: the state stays as it was
    vista_probed_ = params;
    std::promise<terrain::Heightmap> cpu;
    vista_probe_cpu_ = cpu.get_future();
    vista_probe_polls_ = 0;
    cpu_fallbacks_.start(probe, std::move(cpu), {});
    vista_check_ = VistaCheck::probing;
}

void GpuTileSource::advance_vista_check() {
    using namespace std::chrono_literals;
    if (vista_check_ != VistaCheck::probing || !vista_probe_gpu_.has_value() ||
        !core::async_result_ready(vista_probe_cpu_, vista_probe_polls_)) {
        return;
    }
    const terrain::Heightmap cpu = vista_probe_cpu_.get();
    const terrain::Heightmap gpu = std::move(*vista_probe_gpu_);
    conclude_vista_check(gpu, cpu);
}

void GpuTileSource::conclude_vista_check(const terrain::Heightmap& gpu,
                                         const terrain::Heightmap& cpu) {
    const bool comparable = gpu.valid() && cpu.valid() && gpu.heights.size() == cpu.heights.size();
    std::size_t differing = 0;
    for (std::size_t i = 0; comparable && i < gpu.heights.size(); ++i) {
        if (std::memcmp(&gpu.heights[i], &cpu.heights[i], sizeof(float)) != 0) ++differing;
    }
    std::vector<TerrainVistaSynth::Result> held = std::move(held_vista_);
    reset_vista_check();
    if (comparable && differing == 0) {
        vista_check_ = VistaCheck::exact;
        vista_verified_.push_back(vista_probed_);
        core::log(core::LogLevel::info, "terrain",
                  "vista GPU synthesis matches the CPU reference bit for bit on this device");
        // Through deliver(): this shape's tiles are released; the first of
        // another shape (requested while this probe ran) starts its own probe
        // and the rest wait for it.
        for (TerrainVistaSynth::Result& r : held) deliver(std::move(r));
        // Requests of another shape still on the GPU: probe now rather than
        // when their first tile lands.
        if (vista_check_ == VistaCheck::exact) {
            for (const auto& [id, pending] : pending_) {
                if ((id & vista_id_bit) != 0 && !vista_shape_verified(pending.params)) {
                    start_vista_check(pending.params);
                    break;
                }
            }
        }
        return;
    }
    vista_check_ = VistaCheck::inexact;
    if (comparable) {
        core::log(core::LogLevel::warn, "terrain",
                  "vista GPU synthesis differs from the CPU reference on this device ({} of {} "
                  "base texels); vista tiles generate on the CPU from now on",
                  differing, gpu.heights.size());
    } else {
        core::log(core::LogLevel::warn, "terrain",
                  "vista GPU synthesis could not be checked against the CPU reference; vista "
                  "tiles generate on the CPU from now on");
    }
    // Every vista tile held or still on the GPU is regenerated on the CPU.
    std::vector<std::uint64_t> ids;
    for (const auto& [id, pending] : pending_) {
        if ((id & vista_id_bit) != 0) ids.push_back(id);
    }
    for (const std::uint64_t id : ids) {
        vista_.cancel(id & ~vista_id_bit);
        fall_back_to_cpu(id);
    }
}

void GpuTileSource::reset_vista_check() {
    if (vista_check_ == VistaCheck::probing) {
        vista_.cancel(vista_probe_id_);
        vista_check_ = VistaCheck::unchecked;
    }
    vista_probe_id_ = 0;
    vista_probe_gpu_.reset();
    vista_probe_cpu_ = {}; // the worker, if still running, is cancelled with the others
    held_vista_.clear();
}

void GpuTileSource::fall_back_to_cpu(std::uint64_t id) {
    const auto it = pending_.find(id);
    if (it == pending_.end()) return;
    // The request's token goes with it: cancelling the tile still stops the
    // CPU generation, as it would have stopped the GPU job (#78).
    cpu_fallbacks_.start(it->second.params, std::move(it->second.promise),
                         std::move(it->second.cancel));
    pending_.erase(it);
}

namespace {

// A parked tile is released once its height, paint and field images have
// all been taken.
[[nodiscard]] bool emptied(const rhi::GpuImage& a, const rhi::GpuImage& b, const rhi::GpuImage& c) {
    return a.handle() == VK_NULL_HANDLE && b.handle() == VK_NULL_HANDLE &&
           c.handle() == VK_NULL_HANDLE;
}

} // namespace

std::optional<rhi::GpuImage> GpuTileSource::take_fields(std::uint64_t gpu_tile) {
    const auto it = parked_.find(gpu_tile);
    if (it == parked_.end() || it->second.fields.handle() == VK_NULL_HANDLE) return std::nullopt;
    rhi::GpuImage fields = std::move(it->second.fields);
    if (emptied(it->second.image, it->second.paint, it->second.fields)) parked_.erase(it);
    return fields;
}

std::optional<rhi::GpuImage> GpuTileSource::take_image(std::uint64_t gpu_tile) {
    const auto it = parked_.find(gpu_tile);
    if (it == parked_.end() || it->second.image.handle() == VK_NULL_HANDLE) return std::nullopt;
    rhi::GpuImage image = std::move(it->second.image);
    if (emptied(it->second.image, it->second.paint, it->second.fields)) parked_.erase(it);
    return image;
}

std::optional<rhi::GpuImage> GpuTileSource::take_paint_image(std::uint64_t gpu_tile) {
    const auto it = parked_.find(gpu_tile);
    if (it == parked_.end() || it->second.paint.handle() == VK_NULL_HANDLE) return std::nullopt;
    rhi::GpuImage paint = std::move(it->second.paint);
    if (emptied(it->second.image, it->second.paint, it->second.fields)) parked_.erase(it);
    return paint;
}

} // namespace engine::renderer
