// BiomeArena — see include/engine/renderer/biome_arena.hpp.

#include "engine/renderer/biome_arena.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#include "compute_kernel.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"biome arena: " + std::move(what)});
}

constexpr std::uint32_t k_chunk = scene::k_biome_chunk_instances;
constexpr std::uint32_t k_group = 64; // biome_expand.slang numthreads

struct ExpandPush {
    std::uint32_t entry_count = 0;
    std::uint32_t pad[3]{};
};

constexpr std::array<rhi::BindingRequest, 4> k_bindings{{
    {"g_pool", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_parts", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_entries", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_arena", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

constexpr VkDeviceSize align256(VkDeviceSize v) { return (v + 255U) & ~VkDeviceSize{255U}; }

std::uint64_t mix(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6U) + (h >> 2U);
    return h * 0xFF51AFD7ED558CCDULL;
}

// The history-slot owner of a job's part: apart from the InstancedMesh
// owners (entity ids, which are small) by the high tag.
std::uint64_t lod_owner(std::uint64_t salt, const scene::BiomeJobKey& job, std::uint32_t part) {
    std::uint64_t h = mix(0xB10E'0000'0000'0000ULL, salt);
    h = mix(h, job.recipe);
    h = mix(h, static_cast<std::uint32_t>(job.block.x));
    h = mix(h, static_cast<std::uint32_t>(job.block.y));
    h = mix(h, part);
    return h | (1ULL << 63U);
}

} // namespace

bool biome_arena_drawable(const asset::MaterialAsset* material) {
    return material == nullptr ||
           (material->params.flags & (asset::material_blend | asset::material_transmission)) == 0;
}

BiomeArena::BiomeArena() = default;
BiomeArena::~BiomeArena() = default;
BiomeArena::BiomeArena(BiomeArena&&) noexcept = default;
BiomeArena& BiomeArena::operator=(BiomeArena&&) noexcept = default;

std::expected<BiomeArena, core::Error> BiomeArena::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                                                          rhi::PipelineCache& cache,
                                                          const std::string& cooked_shader_dir, Config config) {
    BiomeArena out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.db_fns_ = std::make_unique<rhi::DescriptorBufferFunctions>(
        rhi::DescriptorBufferFunctions::load(device.handle()));
    if (!out.db_fns_->valid()) return fail("descriptor buffer functions unavailable");
    auto kernel = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir, "biome_expand",
                                               k_bindings, sizeof(ExpandPush), "biome expand", "expand_main");
    if (!kernel) return std::unexpected(kernel.error());
    out.kernel_ = std::make_unique<detail::ComputeKernel>(std::move(*kernel));
    for (Slot& slot : out.slots_) {
        auto set = detail::make_descriptor(device, allocator, *out.db_fns_, *out.kernel_);
        if (!set) return std::unexpected(set.error());
        slot.set = std::move(*set);
    }
    for (FoliageWindPass& wind : out.wind_) {
        auto pass = FoliageWindPass::create(device, allocator, cache, cooked_shader_dir);
        if (!pass) return std::unexpected(pass.error());
        wind = std::move(*pass);
    }
    // The whole arena is bound as one storage-buffer range (here and in the
    // cull pass) and is one allocation: neither device limit may be passed.
    const VkDeviceSize limit = std::min<VkDeviceSize>(device.properties().limits.maxStorageBufferRange,
                                                      device.max_memory_allocation_size());
    out.max_chunks_ = static_cast<std::uint32_t>(limit / (VkDeviceSize{k_chunk} * sizeof(InstanceData)));
    if (auto ok = out.set_capacity(config.capacity_chunks); !ok) return std::unexpected(ok.error());
    return out;
}

std::expected<void, core::Error> BiomeArena::allocate(std::uint32_t chunks) {
    // The published capacity (and with it the planner's budget) is set only
    // once the buffer exists: 0 while there is none.
    config_.capacity_chunks = 0;
    free_chunks_.clear();
    quarantine_.clear();
    arena_ = rhi::GpuBuffer{};
    if (chunks == 0) return {};
    if (simulate_failure_) return fail("arena of " + std::to_string(chunks) + " chunks: simulated failure");
    const VkDeviceSize bytes = VkDeviceSize{chunks} * k_chunk * sizeof(InstanceData);
    auto buffer = allocator_->create_buffer(bytes,
                                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                                VK_BUFFER_USAGE_TRANSFER_SRC_BIT, // tests read it back
                                            VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE, 0);
    if (!buffer) return fail("arena of " + std::to_string(chunks) + " chunks: " + buffer.error().message);
    arena_ = std::move(*buffer);
    config_.capacity_chunks = chunks;
    free_chunks_.reserve(chunks);
    for (std::uint32_t c = chunks; c > 0; --c) free_chunks_.push_back(c - 1);
    return {};
}

std::expected<void, core::Error> BiomeArena::set_capacity(std::uint32_t chunks) {
    if (!valid()) return fail("not created");
    if (chunks > max_chunks_) {
        if (!warned_limit_) {
            std::fprintf(stderr,
                         "[warn] biome: the draw arena is limited to %u chunks (%llu part-instances) by the "
                         "device's maxStorageBufferRange / maxMemoryAllocationSize\n",
                         max_chunks_, static_cast<unsigned long long>(max_chunks_) * k_chunk);
            warned_limit_ = true;
        }
        chunks = max_chunks_;
    }
    if (chunks == requested_) {
        const bool failed = chunks > 0 && arena_.handle() == VK_NULL_HANDLE;
        if (!failed) return {};
        // A failed allocation is retried, every k_retry_frames calls.
        if (retry_in_ > 0) {
            --retry_in_;
            return {};
        }
    }
    requested_ = chunks;
    // The frames in flight may still draw from the old buffer.
    if (arena_.handle() != VK_NULL_HANDLE) retired_.push_back({std::move(arena_), biome_place_ring});
    entries_.clear();
    for (Slot& slot : slots_) slot.staged.clear();
    auto ok = allocate(chunks);
    retry_in_ = ok ? 0U : k_retry_frames;
    error_ = ok ? std::string{} : ok.error().message;
    refresh_stats();
    return ok;
}

void BiomeArena::refresh_stats() {
    stats_.capacity = std::uint64_t{config_.capacity_chunks} * k_chunk;
    stats_.chunks = config_.capacity_chunks - static_cast<std::uint32_t>(free_chunks_.size() + quarantine_.size());
    stats_.quarantined = static_cast<std::uint32_t>(quarantine_.size());
    stats_.entries = static_cast<std::uint32_t>(entries_.size());
    stats_.used = 0;
    for (const auto& [key, e] : entries_) stats_.used += e.count;
}

void BiomeArena::release(const EntryKey& key, bool quarantine) {
    const auto it = entries_.find(key);
    if (it == entries_.end()) return;
    for (const std::uint32_t c : it->second.chunks) {
        if (quarantine) {
            quarantine_.emplace_back(biome_place_ring, c);
        } else {
            free_chunks_.push_back(c);
        }
    }
    entries_.erase(it);
}

void BiomeArena::rollback(Slot& slot) {
    // Never written: the chunks can be reused at once.
    for (const EntryKey& key : slot.staged) release(key, false);
    slot.staged.clear();
    slot.entry_count = 0;
}

std::expected<void, core::Error> BiomeArena::prepare(const BiomePlacePass& place,
                                                     std::span<const BiomeArenaRecipe> recipes,
                                                     std::uint64_t salt, LodSlots& lod) {
    if (!valid()) return fail("not created");
    if (!slots_[ring_].recorded) rollback(slots_[ring_]);
    ring_ = (ring_ + 1) % biome_place_ring;
    Slot& slot = slots_[ring_];
    slot.staged.clear();
    slot.entry_count = 0;
    slot.recorded = false;
    for (auto& [frames, chunk] : quarantine_) --frames;
    std::erase_if(quarantine_, [&](const auto& q) {
        if (q.first > 0) return false;
        free_chunks_.push_back(q.second);
        return true;
    });
    for (Retired& r : retired_) --r.frames;
    std::erase_if(retired_, [](const Retired& r) { return r.frames == 0; });

    // Drop what no longer matches its job or model. A job that is still
    // placed but changed (its model, ground or history slots) is expanded
    // anew into fresh chunks while its old ones wait out the quarantine: when
    // the arena is nearly full, its placements disappear for up to
    // biome_place_ring frames until chunks come free (stats().waiting). Such
    // changes are edits, not streaming, so the cost is accepted over keeping
    // two copies drawn.
    const auto& placed = place.placed();
    std::vector<EntryKey> gone;
    for (const auto& [key, e] : entries_) {
        const auto p = placed.find(key.job);
        const bool keep = p != placed.end() && p->second.signature == e.signature &&
                          key.job.recipe < recipes.size() && recipes[key.job.recipe].revision == e.revision &&
                          key.part < recipes[key.job.recipe].parts.size();
        if (!keep) gone.push_back(key);
    }
    for (const EntryKey& key : gone) release(key, true);

    // Key every placed job and part, and stage the new ones.
    std::vector<std::uint32_t> part_base(recipes.size() + 1, 0);
    for (std::size_t r = 0; r < recipes.size(); ++r) {
        part_base[r + 1] = part_base[r] + static_cast<std::uint32_t>(recipes[r].parts.size());
    }
    std::vector<Stage> stages;
    stats_.waiting = 0;
    for (const auto& [job, p] : placed) {
        if (p.count == 0 || job.recipe >= recipes.size()) continue;
        const BiomeArenaRecipe& recipe = recipes[job.recipe];
        for (std::uint32_t part = 0; part < recipe.parts.size(); ++part) {
            const EntryKey key{job, part};
            const LodSlots::Range range = lod.range(lod_owner(salt, job, part), p.count);
            const auto it = entries_.find(key);
            if (it != entries_.end()) {
                if (it->second.lod.base == range.base && it->second.lod.tag == range.tag) continue;
                release(key, true); // its baked history keys are stale
            }
            const std::uint32_t need = (p.count + k_chunk - 1) / k_chunk;
            if (free_chunks_.size() < need || p.chunks.size() < need) {
                ++stats_.waiting;
                continue;
            }
            Entry e;
            e.signature = p.signature;
            e.revision = recipe.revision;
            e.lod = range;
            e.count = p.count;
            for (std::uint32_t k = 0; k < need; ++k) {
                e.chunks.push_back(free_chunks_.back());
                free_chunks_.pop_back();
                Stage s;
                s.src = p.chunks[k] * k_chunk;
                s.dst = e.chunks.back() * k_chunk;
                s.count = std::min(k_chunk, p.count - k * k_chunk);
                s.part = part_base[job.recipe] + part;
                s.lod_tag = range.tag;
                s.lod_base = range.tag != 0 ? range.base + k * k_chunk : 0U;
                stages.push_back(s);
            }
            entries_.emplace(key, std::move(e));
            slot.staged.push_back(key);
        }
    }

    refresh_stats();
    stats_.expanding = static_cast<std::uint32_t>(slot.staged.size());
    if (stages.empty()) return {};

    // Inputs: every part's local matrix | the stages, 256-aligned.
    std::vector<glm::mat4> locals;
    locals.reserve(part_base.back());
    for (const BiomeArenaRecipe& r : recipes) {
        for (const BiomeArenaPart& part : r.parts) locals.push_back(part.local);
    }
    const VkDeviceSize parts_bytes = locals.size() * sizeof(glm::mat4);
    const VkDeviceSize o_stages = align256(parts_bytes);
    const VkDeviceSize stages_bytes = stages.size() * sizeof(Stage);
    std::vector<std::byte> bytes(o_stages + stages_bytes);
    std::memcpy(bytes.data(), locals.data(), parts_bytes);
    std::memcpy(bytes.data() + o_stages, stages.data(), stages_bytes);
    auto base = slot.inputs.upload_bytes(*device_, *allocator_, bytes.data(), bytes.size());
    if (!base) return std::unexpected(base.error());
    slot.parts = *base;
    slot.parts_bytes = parts_bytes;
    slot.stages = *base + o_stages;
    slot.stages_bytes = stages_bytes;
    slot.entry_count = static_cast<std::uint32_t>(stages.size());
    return {};
}

rhi::ResourceHandle BiomeArena::add_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle pool,
                                             VkDeviceAddress pool_address, VkDeviceSize pool_bytes) {
    Slot& slot = slots_[ring_];
    if (slot.entry_count == 0) slot.recorded = true; // nothing staged to commit
    if (!valid() || arena_.handle() == VK_NULL_HANDLE || entries_.empty()) return {};
    // Earlier frames' expansions (other chunks) are ordered before this
    // frame's reads by the barrier the import asks for.
    const rhi::ResourceHandle arena = graph.import_buffer("biome arena", arena_.handle(), arena_.size(),
                                                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                                          VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    if (slot.entry_count == 0) return arena;
    if (!pool.valid() || pool_address == 0) {
        // Nothing to expand from: drop what was staged.
        rollback(slot);
        slot.recorded = true;
        refresh_stats();
        stats_.expanding = 0;
        return entries_.empty() ? rhi::ResourceHandle{} : arena;
    }
    slot.set.write_storage_buffer(kernel_->slots[0], pool_address, pool_bytes);
    slot.set.write_storage_buffer(kernel_->slots[1], slot.parts, std::max<VkDeviceSize>(slot.parts_bytes, 64));
    slot.set.write_storage_buffer(kernel_->slots[2], slot.stages, slot.stages_bytes);
    slot.set.write_storage_buffer(kernel_->slots[3], rhi::buffer_device_address(device_->handle(), arena_),
                                  arena_.size());
    Slot* s = &slot;
    const detail::ComputeKernel* kernel = kernel_.get();
    graph.add_pass("biome_expand", rhi::PassType::compute)
        .reads(pool, rhi::ResourceUsage::buffer_read_compute)
        .writes(arena, rhi::ResourceUsage::buffer_write_compute)
        .execute([s, kernel](rhi::PassContext& ctx) {
            s->recorded = true; // commits what prepare() staged
            ExpandPush push;
            push.entry_count = s->entry_count;
            kernel->dispatch(ctx.cmd(), s->set, &push, k_chunk / k_group, s->entry_count, 1);
        });
    return arena;
}

std::expected<GpuInstanceWind, core::Error>
BiomeArena::add_wind_to_graph(rhi::RenderGraph& graph, rhi::ResourceHandle arena,
                              std::span<const BiomeArenaRecipe> recipes, const FoliageWindInput& input) {
    wind_records_.clear();
    wind_record_of_.clear();
    stats_.wind_records = 0;
    stats_.wind_dropped = 0;
    if (!arena.valid() || !input.enabled || entries_.empty()) return GpuInstanceWind{};
    // One record per bending (recipe, part), equal ones shared.
    for (std::uint32_t r = 0; r < recipes.size(); ++r) {
        for (std::uint32_t p = 0; p < recipes[r].parts.size(); ++p) {
            const FoliageWindDraw& w = recipes[r].parts[p].wind;
            if (!w.moves()) continue;
            const auto it = std::ranges::find(wind_records_, w);
            const auto index = static_cast<std::uint32_t>(it - wind_records_.begin());
            if (it == wind_records_.end()) wind_records_.push_back(w);
            wind_record_of_[{r, p}] = index;
        }
    }
    if (wind_records_.empty()) return GpuInstanceWind{};
    // Each bending (recipe, part)'s runs: up to 64 records of one chunk each.
    struct Group {
        std::vector<FoliageWindRun> runs;
        std::uint64_t               records = 0;
    };
    std::map<std::pair<std::uint32_t, std::uint32_t>, Group> groups;
    for (const auto& [key, e] : entries_) {
        const auto rec = wind_record_of_.find({key.job.recipe, key.part});
        if (rec == wind_record_of_.end()) continue;
        Group& g = groups[rec->first];
        for (std::size_t k = 0; k < e.chunks.size(); ++k) {
            const std::uint32_t count = std::min(k_chunk, e.count - static_cast<std::uint32_t>(k) * k_chunk);
            for (std::uint32_t t = 0; t < count; t += k_group) {
                g.runs.push_back({e.chunks[k] * k_chunk + t, std::min(k_group, count - t), rec->second, 0});
            }
            g.records += count;
        }
    }
    // The budget takes whole parts, in (recipe, part) order: a part over it
    // gets no record and its draw stays still (as the CPU path keeps a draw
    // over budget still), so no draw reads wind that was never written.
    std::vector<FoliageWindRun> runs;
    std::uint32_t span = 0; // the output covers the records up to the last bending one
    std::uint64_t total = 0;
    for (auto& [rp, g] : groups) {
        if (total + g.records > wind_budget_) {
            wind_record_of_.erase(rp);
            ++stats_.wind_dropped;
            if (!warned_wind_budget_) {
                std::fprintf(stderr,
                             "[warn] biome wind: bending placements over the budget of %u records stay still\n",
                             wind_budget_);
                warned_wind_budget_ = true;
            }
            continue;
        }
        total += g.records;
        for (const FoliageWindRun& run : g.runs) span = std::max(span, run.first + run.live);
        runs.insert(runs.end(), g.runs.begin(), g.runs.end());
    }
    // Parts that do not bend keep no record; with every bending part
    // dropped, nothing is evaluated.
    for (auto it = wind_record_of_.begin(); it != wind_record_of_.end();) {
        it = groups.contains(it->first) ? std::next(it) : wind_record_of_.erase(it);
    }
    stats_.wind_records = total;
    if (runs.empty()) return GpuInstanceWind{};
    auto binding = wind_[ring_].add_runs_to_graph(
        graph, "biome_wind", rhi::buffer_device_address(device_->handle(), arena_), arena,
        span, wind_records_, runs, input);
    if (!binding) return std::unexpected(binding.error());
    if (!binding->active()) return GpuInstanceWind{};
    return GpuInstanceWind{binding->wind, binding->draws, binding->buffer};
}

void BiomeArena::append_draws(rhi::ResourceHandle arena, std::span<const BiomeArenaRecipe> recipes,
                              InstancedDrawList& opaque, InstancedDrawList* shadow,
                              const GpuInstanceWind& wind) const {
    if (!arena.valid() || entries_.empty()) return;
    const GpuInstanceSource source{rhi::buffer_device_address(device_->handle(), arena_), arena_.size(), arena};
    // Runs per (recipe, part), in key order (recipe, block, part): stable.
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<InstanceRun>> runs;
    for (const auto& [key, e] : entries_) {
        std::vector<InstanceRun>& list = runs[{key.job.recipe, key.part}];
        for (std::size_t k = 0; k < e.chunks.size(); ++k) {
            const auto first = static_cast<std::uint32_t>(k) * k_chunk;
            list.push_back({e.chunks[k] * k_chunk, std::min(k_chunk, e.count - first)});
        }
    }
    for (const auto& [rp, list] : runs) {
        if (rp.first >= recipes.size() || rp.second >= recipes[rp.first].parts.size()) continue;
        const BiomeArenaRecipe& recipe = recipes[rp.first];
        const BiomeArenaPart& part = recipe.parts[rp.second];
        if (part.mesh == nullptr || !biome_arena_drawable(part.material)) continue;
        InstancedDraw d;
        d.mesh = part.mesh;
        d.material = part.material;
        d.shadow_distance = recipe.shadow_distance;
        d.lod_bias = recipe.lod_bias;
        if (const auto rec = wind_record_of_.find(rp); wind.active() && rec != wind_record_of_.end()) {
            // Bending: its record, and bounds grown by the reach (as
            // apply_foliage_wind grows a drawn item's).
            d.wind = part.wind;
            d.gpu_wind_draw = rec->second;
            d.bounds = foliage_wind_bounds(part.mesh->bounds, part.wind);
        }
        opaque.gpu = source;
        if (wind.active()) opaque.gpu_wind = wind;
        (void)append_gpu_draw(opaque, d, list);
        if (shadow != nullptr && recipe.cast_shadows) {
            shadow->gpu = source;
            if (wind.active()) shadow->gpu_wind = wind;
            (void)append_gpu_draw(*shadow, d, list);
        }
    }
}

} // namespace engine::renderer
