// BiomePlacePass — see include/engine/renderer/biome_place_pass.hpp.

#include "engine/renderer/biome_place_pass.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "compute_kernel.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/biome_place.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"biome place: " + std::move(what)});
}

// biome_place.slang PassTile / PassJob / PassPush.
struct PassTile {
    float         origin[3];
    float         size;
    float         inv_texel;
    float         texel;
    std::int32_t  top;
    std::uint32_t has_fields;
    std::uint32_t pad[4];
};
static_assert(sizeof(PassTile) == 48);

struct PassJob {
    std::uint32_t recipe = 0;
    std::int32_t  x0 = 0;
    std::int32_t  z0 = 0;
    std::uint32_t nx = 0;
    std::uint32_t nz = 0;
    std::uint32_t segment_base = 0;
    std::uint32_t chunk_base = 0;
    std::uint32_t pad = 0;
    float         block_lo[2] = {};
    float         block_hi[2] = {};
};
static_assert(sizeof(PassJob) == 48);

struct PassPush {
    std::uint32_t seed = 0;
    std::uint32_t recipe_count = 0;
    std::uint32_t tile_count = 0;
    std::uint32_t job = 0;
};

constexpr std::array<rhi::BindingRequest, 6> k_count_bindings{{
    {"g_recipes", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_tiles", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_jobs", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_heights", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_fields", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_counts", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};
constexpr std::array<rhi::BindingRequest, 8> k_write_bindings{{
    {"g_recipes", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_tiles", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_jobs", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_heights", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_fields", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_offsets", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_chunks", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_instances", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

// A job's lattice range: the cells whose candidates can fall in its block
// (a candidate stays inside its cell; one cell of slack on each side).
struct Range {
    std::int32_t  x0 = 0;
    std::int32_t  z0 = 0;
    std::uint32_t n = 0; // cells per side
};

Range range_of(const scene::BiomeJobKey& key, float cell) {
    const glm::vec2 lo = scene::biome_block_min(key.block);
    Range r;
    r.x0 = static_cast<std::int32_t>(std::floor(lo.x / cell)) - 1;
    r.z0 = static_cast<std::int32_t>(std::floor(lo.y / cell)) - 1;
    r.n = static_cast<std::uint32_t>(std::ceil(scene::k_biome_block_m / cell)) + 3U;
    return r;
}

std::uint32_t segments_of(const Range& r) {
    return (r.n * r.n + biome_place_segment - 1) / biome_place_segment;
}

constexpr VkDeviceSize align256(VkDeviceSize v) { return (v + 255U) & ~VkDeviceSize{255U}; }

} // namespace

BiomePlacePass::BiomePlacePass() = default;
BiomePlacePass::~BiomePlacePass() = default;
BiomePlacePass::BiomePlacePass(BiomePlacePass&&) noexcept = default;
BiomePlacePass& BiomePlacePass::operator=(BiomePlacePass&&) noexcept = default;

std::expected<BiomePlacePass, core::Error>
BiomePlacePass::create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
                       const rhi::TransferContext& transfer, const std::string& cooked_shader_dir, Config config) {
    if (config.budget_chunks == 0) return fail("the instance budget is 0 chunks");
    BiomePlacePass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.config_ = config;
    out.planner_ = scene::BiomeBlockPlanner({.budget_chunks = config.budget_chunks});
    out.db_fns_ = std::make_unique<rhi::DescriptorBufferFunctions>(
        rhi::DescriptorBufferFunctions::load(device.handle()));
    if (!out.db_fns_->valid()) return fail("descriptor buffer functions unavailable");
    // Strict float: the kernels reproduce the CPU reference bit for bit.
    auto count = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir, "biome_place",
                                              k_count_bindings, sizeof(PassPush), "biome place count", "count_main",
                                              true);
    if (!count) return std::unexpected(count.error());
    auto write = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir, "biome_place",
                                              k_write_bindings, sizeof(PassPush), "biome place write", "write_main",
                                              true);
    if (!write) return std::unexpected(write.error());
    out.count_kernel_ = std::make_unique<detail::ComputeKernel>(std::move(*count));
    out.write_kernel_ = std::make_unique<detail::ComputeKernel>(std::move(*write));

    // Unused tile slots and classic tiles' fields read 1x1 stand-ins.
    const float zero = 0.0F;
    const std::array<std::uint16_t, 4> no_fields{};
    auto h = rhi::upload_device_image(allocator, transfer, &zero, sizeof zero, {1, 1}, VK_FORMAT_R32_SFLOAT);
    if (!h) return std::unexpected(h.error());
    auto f = rhi::upload_device_image(allocator, transfer, no_fields.data(), sizeof no_fields, {1, 1},
                                      VK_FORMAT_R16G16B16A16_UNORM);
    if (!f) return std::unexpected(f.error());
    out.dummy_height_ = std::move(*h);
    out.dummy_fields_ = std::move(*f);
    auto hv = rhi::create_image_view(device.handle(), out.dummy_height_.handle(), VK_FORMAT_R32_SFLOAT);
    if (!hv) return std::unexpected(hv.error());
    auto fv = rhi::create_image_view(device.handle(), out.dummy_fields_.handle(), VK_FORMAT_R16G16B16A16_UNORM);
    if (!fv) return std::unexpected(fv.error());
    out.dummy_height_view_ = std::move(*hv);
    out.dummy_fields_view_ = std::move(*fv);

    const VkDeviceSize pool_bytes = VkDeviceSize{config.budget_chunks} * scene::k_biome_chunk_instances *
                                    sizeof(BiomeInstanceGpu);
    auto pool = allocator.create_buffer(pool_bytes,
                                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                            VK_BUFFER_USAGE_TRANSFER_SRC_BIT, // tests read it back
                                        VMA_MEMORY_USAGE_AUTO, 0);
    if (!pool) return fail("instance pool: " + pool.error().message);
    out.pool_ = std::move(*pool);
    out.free_chunks_.reserve(config.budget_chunks);
    for (std::uint32_t c = config.budget_chunks; c > 0; --c) out.free_chunks_.push_back(c - 1);

    for (Slot& slot : out.slots_) {
        auto cs = detail::make_descriptor(device, allocator, *out.db_fns_, *out.count_kernel_);
        if (!cs) return std::unexpected(cs.error());
        auto ws = detail::make_descriptor(device, allocator, *out.db_fns_, *out.write_kernel_);
        if (!ws) return std::unexpected(ws.error());
        slot.count_set = std::move(*cs);
        slot.write_set = std::move(*ws);
    }
    return out;
}

std::expected<void, core::Error> BiomePlacePass::read_counts(Slot& slot) {
    if (slot.counting.empty()) return {};
    if (auto ok = slot.counts.invalidate_mapped(); !ok) return std::unexpected(ok.error());
    const auto* words = static_cast<const std::uint32_t*>(slot.counts.mapped());
    for (const Dispatch& d : slot.counting) {
        Counted c;
        c.signature = d.signature;
        c.segments.assign(words + d.segment_base, words + d.segment_base + d.segments);
        std::uint64_t total = 0;
        for (const std::uint32_t n : c.segments) total += n;
        const auto it = in_flight_.find(d.key);
        if (it != in_flight_.end() && it->second == d.signature) in_flight_.erase(it);
        planner_.set_count(d.key, d.signature, static_cast<std::uint32_t>(std::min<std::uint64_t>(total, 0xFFFFFFFFU)));
        counted_[d.key] = std::move(c);
    }
    return {};
}

void BiomePlacePass::rollback(Slot& slot) {
    for (const Dispatch& d : slot.counting) {
        const auto it = in_flight_.find(d.key);
        if (it != in_flight_.end() && it->second == d.signature) in_flight_.erase(it);
    }
    for (const Dispatch& d : slot.writing) {
        const auto it = placed_.find(d.key);
        if (it != placed_.end() && it->second.signature == d.signature) release(d.key);
    }
    slot.counting.clear();
    slot.writing.clear();
}

void BiomePlacePass::release(const scene::BiomeJobKey& key) {
    const auto it = placed_.find(key);
    if (it == placed_.end()) return;
    for (const std::uint32_t c : it->second.chunks) quarantine_.emplace_back(biome_place_ring, c);
    placed_.erase(it);
}

std::expected<void, core::Error> BiomePlacePass::prepare(const scene::Biome* biome, std::uint64_t generation,
                                                         const glm::vec3& camera,
                                                         std::span<const BiomePlaceTile> tiles,
                                                         std::span<const std::uint32_t> recipe_parts) {
    if (!valid()) return fail("not created");
    // The last frame staged work that was never recorded: undo it now,
    // before anything reads its jobs as placed.
    if (!slots_[ring_].recorded) rollback(slots_[ring_]);
    ring_ = (ring_ + 1) % biome_place_ring;
    Slot& slot = slots_[ring_];
    // This slot's frame finished (the ring is longer than the frames in
    // flight): its counts are on the host.
    if (slot.recorded) {
        if (auto ok = read_counts(slot); !ok) return ok;
    }
    slot.counting.clear();
    slot.writing.clear();
    slot.recorded = false;
    // Chunks freed biome_place_ring frames ago are no longer read.
    for (auto& [frames, chunk] : quarantine_) --frames;
    std::erase_if(quarantine_, [&](const auto& q) {
        if (q.first > 0) return false;
        free_chunks_.push_back(q.second);
        return true;
    });

    static const scene::Biome k_empty{};
    const scene::Biome& b = biome != nullptr ? *biome : k_empty;
    tiles = tiles.first(std::min<std::size_t>(tiles.size(), biome_place_max_tiles));
    std::vector<scene::BiomeTileRef> refs;
    refs.reserve(tiles.size());
    for (const BiomePlaceTile& t : tiles) refs.push_back({glm::vec2(t.origin.x, t.origin.z), t.size_m, t.revision});
    (void)planner_.update(b, biome != nullptr ? generation : 0, glm::vec2(camera.x, camera.z), refs, recipe_parts);

    // Free the jobs that left or whose ground changed; forget stale counts.
    std::map<scene::BiomeJobKey, const scene::BiomeJob*> live;
    for (const scene::BiomeJob& j : planner_.jobs()) live.emplace(j.key, &j);
    std::vector<scene::BiomeJobKey> gone;
    for (const auto& [key, p] : placed_) {
        const auto it = live.find(key);
        if (it == live.end() || !it->second->admitted || it->second->signature != p.signature) gone.push_back(key);
    }
    for (const scene::BiomeJobKey& key : gone) release(key);
    std::erase_if(counted_, [&](const auto& kv) {
        const auto it = live.find(kv.first);
        return it == live.end() || it->second->signature != kv.second.signature;
    });
    std::erase_if(in_flight_, [&](const auto& kv) {
        const auto it = live.find(kv.first);
        return it == live.end() || it->second->signature != kv.second;
    });

    auto staged = stage(slot, b, tiles);
    if (!staged) return staged;
    stats_.jobs = static_cast<std::uint32_t>(planner_.jobs().size());
    stats_.placed = static_cast<std::uint32_t>(placed_.size());
    stats_.dropped = planner_.dropped();
    stats_.chunks = planner_.admitted_chunks();
    stats_.instances = 0;
    for (const auto& [key, p] : placed_) stats_.instances += p.count;
    stats_.counting = static_cast<std::uint32_t>(slot.counting.size());
    stats_.writing = static_cast<std::uint32_t>(slot.writing.size());
    return {};
}

std::expected<void, core::Error> BiomePlacePass::stage(Slot& slot, const scene::Biome& biome,
                                                       std::span<const BiomePlaceTile> tiles) {
    std::vector<scene::BiomeRecipeConstants> recipes;
    std::vector<std::uint32_t> contest;
    for (std::uint32_t i = 0; i < biome.recipes.size(); ++i) {
        recipes.push_back(scene::biome_recipe_constants(biome.recipes[i], i));
        contest.push_back(scene::biome_contest_cells(biome, i));
    }

    // This frame's work, in the planner's order, within the cell budget.
    std::vector<PassJob> jobs;
    std::vector<std::uint32_t> offsets;
    std::vector<std::uint32_t> chunk_table;
    std::uint32_t count_segments = 0;
    std::uint64_t spent = 0;
    for (const scene::BiomeJob& j : planner_.jobs()) {
        const float cell = recipes[j.key.recipe].cell;
        const Range r = range_of(j.key, cell);
        const std::uint64_t cost = std::uint64_t{r.n} * r.n * (1U + contest[j.key.recipe]);
        const bool write = j.admitted && !placed_.contains(j.key);
        const bool count = !j.count && !in_flight_.contains(j.key);
        if (!write && !count) continue;
        if (spent > 0 && spent + cost > config_.cells_per_frame) break;
        PassJob pj;
        pj.recipe = j.key.recipe;
        pj.x0 = r.x0;
        pj.z0 = r.z0;
        pj.nx = r.n;
        pj.nz = r.n;
        const glm::vec2 lo = scene::biome_block_min(j.key.block);
        pj.block_lo[0] = lo.x;
        pj.block_lo[1] = lo.y;
        pj.block_hi[0] = lo.x + scene::k_biome_block_m;
        pj.block_hi[1] = lo.y + scene::k_biome_block_m;
        Dispatch d;
        d.key = j.key;
        d.signature = j.signature;
        d.segments = segments_of(r);
        if (write) {
            const auto c = counted_.find(j.key);
            if (c == counted_.end() || c->second.signature != j.signature) continue; // cannot happen: admitted => counted
            const std::uint32_t need = j.chunks();
            if (free_chunks_.size() < need) continue; // still in quarantine: next frames
            BiomePlacedJob placed;
            placed.signature = j.signature;
            placed.count = *j.count;
            for (std::uint32_t k = 0; k < need; ++k) {
                placed.chunks.push_back(free_chunks_.back());
                free_chunks_.pop_back();
            }
            if (placed.count > 0) {
                pj.segment_base = static_cast<std::uint32_t>(offsets.size());
                std::uint32_t prefix = 0;
                for (const std::uint32_t n : c->second.segments) {
                    offsets.push_back(prefix);
                    prefix += n;
                }
                pj.chunk_base = static_cast<std::uint32_t>(chunk_table.size());
                chunk_table.insert(chunk_table.end(), placed.chunks.begin(), placed.chunks.end());
                d.job = static_cast<std::uint32_t>(jobs.size());
                d.segment_base = pj.segment_base;
                jobs.push_back(pj);
                slot.writing.push_back(d);
            }
            placed_[j.key] = std::move(placed);
        } else {
            pj.segment_base = count_segments;
            d.segment_base = count_segments;
            count_segments += d.segments;
            d.job = static_cast<std::uint32_t>(jobs.size());
            jobs.push_back(pj);
            slot.counting.push_back(d);
            in_flight_[j.key] = j.signature;
        }
        spent += cost;
    }
    if (slot.counting.empty() && slot.writing.empty()) return {};

    // Inputs: recipes | tiles | jobs | offsets | chunk table, 256-aligned.
    std::vector<PassTile> table;
    for (const BiomePlaceTile& t : tiles) {
        PassTile pt{};
        pt.origin[0] = t.origin.x;
        pt.origin[1] = t.origin.y;
        pt.origin[2] = t.origin.z;
        pt.size = t.size_m;
        // As terrain::Heightmap computes them, so the texel lookups match.
        const float texel = t.size_m / static_cast<float>(t.resolution - 1);
        pt.texel = texel;
        pt.inv_texel = 1.0F / texel;
        pt.top = static_cast<std::int32_t>(t.resolution) - 1;
        pt.has_fields = t.fields != VK_NULL_HANDLE ? 1U : 0U;
        table.push_back(pt);
    }
    if (table.empty()) table.push_back(PassTile{}); // never read (tile_count 0)
    if (offsets.empty()) offsets.push_back(0);
    if (chunk_table.empty()) chunk_table.push_back(0);
    const VkDeviceSize recipes_bytes = std::max<std::size_t>(recipes.size(), 1) * sizeof(scene::BiomeRecipeConstants);
    const VkDeviceSize o_tiles = align256(recipes_bytes);
    const VkDeviceSize tiles_bytes = table.size() * sizeof(PassTile);
    const VkDeviceSize o_jobs = o_tiles + align256(tiles_bytes);
    const VkDeviceSize jobs_bytes = jobs.size() * sizeof(PassJob);
    const VkDeviceSize o_offsets = o_jobs + align256(jobs_bytes);
    const VkDeviceSize offsets_bytes = offsets.size() * sizeof(std::uint32_t);
    const VkDeviceSize o_chunks = o_offsets + align256(offsets_bytes);
    const VkDeviceSize chunks_bytes = chunk_table.size() * sizeof(std::uint32_t);
    std::vector<std::byte> bytes(o_chunks + chunks_bytes);
    if (!recipes.empty()) std::memcpy(bytes.data(), recipes.data(), recipes.size() * sizeof(recipes[0]));
    std::memcpy(bytes.data() + o_tiles, table.data(), tiles_bytes);
    std::memcpy(bytes.data() + o_jobs, jobs.data(), jobs_bytes);
    std::memcpy(bytes.data() + o_offsets, offsets.data(), offsets_bytes);
    std::memcpy(bytes.data() + o_chunks, chunk_table.data(), chunks_bytes);
    auto base = slot.inputs.upload_bytes(*device_, *allocator_, bytes.data(), bytes.size());
    if (!base) return std::unexpected(base.error());

    // Counts: host-visible, grown as needed (this slot's last frame is done).
    const VkDeviceSize counts_bytes = std::max<VkDeviceSize>(VkDeviceSize{count_segments} * 4U, 256U);
    if (slot.counts.size() < counts_bytes) {
        auto counts = allocator_->create_buffer(
            std::max<VkDeviceSize>(counts_bytes, slot.counts.size() * 2),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!counts) return fail("counts: " + counts.error().message);
        slot.counts = std::move(*counts);
    }

    slot.seed = biome.seed;
    slot.recipe_count = static_cast<std::uint32_t>(recipes.size());
    slot.tile_count = static_cast<std::uint32_t>(tiles.size());
    const auto images = [&](rhi::DescriptorBuffer& set, const detail::ComputeKernel& k) {
        for (std::uint32_t i = 0; i < biome_place_max_tiles; ++i) {
            const BiomePlaceTile* t = i < tiles.size() ? &tiles[i] : nullptr;
            const VkImageView h = t != nullptr ? t->heights : dummy_height_view_.handle();
            const VkImageView f =
                t != nullptr && t->fields != VK_NULL_HANDLE ? t->fields : dummy_fields_view_.handle();
            set.write_sampled_image(k.slots[3], h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, i);
            set.write_sampled_image(k.slots[4], f, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, i);
        }
        set.write_storage_buffer(k.slots[0], *base, recipes_bytes);
        set.write_storage_buffer(k.slots[1], *base + o_tiles, tiles_bytes);
        set.write_storage_buffer(k.slots[2], *base + o_jobs, std::max<VkDeviceSize>(jobs_bytes, 48));
    };
    images(slot.count_set, *count_kernel_);
    slot.count_set.write_storage_buffer(count_kernel_->slots[5],
                                        rhi::buffer_device_address(device_->handle(), slot.counts),
                                        slot.counts.size());
    images(slot.write_set, *write_kernel_);
    slot.write_set.write_storage_buffer(write_kernel_->slots[5], *base + o_offsets, offsets_bytes);
    slot.write_set.write_storage_buffer(write_kernel_->slots[6], *base + o_chunks, chunks_bytes);
    slot.write_set.write_storage_buffer(write_kernel_->slots[7], rhi::buffer_device_address(device_->handle(), pool_),
                                        pool_.size());
    return {};
}

rhi::ResourceHandle BiomePlacePass::add_to_graph(rhi::RenderGraph& graph) {
    if (!valid()) return {};
    Slot& slot = slots_[ring_];
    // Earlier frames' writes to the pool (other chunks) are ordered before
    // this frame's by the barrier the import asks for. The tile images are
    // not graph resources: a tile's heights and fields are complete and in
    // SHADER_READ_ONLY_OPTIMAL before TerrainPass adopts it (its upload or
    // synthesis was waited on) and never written while it is resident, so
    // reading them needs no ordering here (as for the CDLOD pages).
    const rhi::ResourceHandle pool = graph.import_buffer("biome instances", pool_.handle(), pool_.size(),
                                                         VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                                         VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    if (slot.counting.empty() && slot.writing.empty()) {
        slot.recorded = true; // nothing staged to commit
        return pool;
    }
    const rhi::ResourceHandle counts = graph.import_buffer("biome counts", slot.counts.handle(), slot.counts.size());
    const detail::ComputeKernel* count_kernel = count_kernel_.get();
    const detail::ComputeKernel* write_kernel = write_kernel_.get();
    Slot* s = &slot;
    const VkBuffer counts_buffer = slot.counts.handle();
    graph.add_pass("biome_place", rhi::PassType::compute)
        .writes(pool, rhi::ResourceUsage::buffer_write_compute)
        .writes(counts, rhi::ResourceUsage::buffer_write_compute)
        .execute([s, count_kernel, write_kernel, counts_buffer](rhi::PassContext& ctx) {
            s->recorded = true; // commits what prepare() staged
            VkCommandBuffer cmd = ctx.cmd();
            PassPush push;
            push.seed = s->seed;
            push.recipe_count = s->recipe_count;
            push.tile_count = s->tile_count;
            for (const Dispatch& d : s->counting) {
                push.job = d.job;
                count_kernel->dispatch(cmd, s->count_set, &push, d.segments, 1, 1);
            }
            if (!s->counting.empty()) {
                // The CPU reads the counts biome_place_ring frames later.
                VkBufferMemoryBarrier2 to_host{};
                to_host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
                to_host.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                to_host.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
                to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
                to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
                to_host.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                to_host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                to_host.buffer = counts_buffer;
                to_host.size = VK_WHOLE_SIZE;
                VkDependencyInfo dep{};
                dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                dep.bufferMemoryBarrierCount = 1;
                dep.pBufferMemoryBarriers = &to_host;
                vkCmdPipelineBarrier2(cmd, &dep);
            }
            for (const Dispatch& d : s->writing) {
                push.job = d.job;
                write_kernel->dispatch(cmd, s->write_set, &push, d.segments, 1, 1);
            }
        });
    return pool;
}

} // namespace engine::renderer
