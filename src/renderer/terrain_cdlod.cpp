// TerrainCdlod — see engine/renderer/terrain_cdlod.hpp.

#include "engine/renderer/terrain_cdlod.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "compute_kernel.hpp"
#include "terrain_cdlod_layout.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

namespace gpu = cdlod_gpu;
static_assert(gpu::max_pages == cdlod_page_slots);
static_assert(gpu::far_bucket == cdlod_far_bucket);
static_assert(terrain::page_bounds_entries == 5461);

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"terrain cdlod: " + std::move(what)});
}

// terrain_bounds.slang push constants.
struct BoundsPush {
    std::uint32_t slot = 0;
    std::uint32_t resolution = 0;
    std::uint32_t cell_texels = 1;
    std::uint32_t bounds_offset = 0;
};

constexpr std::uint32_t k_bounds_per_frame = 4; // page bounds builds per frame (hitch bound)
// The CDLOD block is read by the draw stages and by compute consumers of the
// selection (terrain_cdlod_probe.slang).
constexpr VkShaderStageFlags k_draw_stages =
    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;

constexpr std::array<rhi::BindingRequest, 7> k_select_resources{{
    {"g_frame", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_bounds", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_nodes", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_scratch", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_patches", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_draws", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_offsets", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};
enum SelectSlot : std::size_t { s_frame, s_bounds, s_nodes, s_scratch, s_patches, s_draws, s_offsets };

// lib/terrain_cdlod_draw.slang's `g_cdlod` ParameterBlock, bound by name.
enum DrawSlot : std::size_t { d_frame, d_pages, d_patches, d_offsets, d_count };
constexpr std::array<rhi::BindingRequest, d_count> k_draw_resources{{
    {"g_cdlod.frame", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cdlod.pages", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_cdlod.patches", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cdlod.offsets", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

// The set Slang gave the CDLOD block in `shader` (any member names it).
[[nodiscard]] std::expected<std::uint32_t, core::Error>
draw_block_set(const rhi::LoadedShader& shader) {
    const rhi::DescriptorBinding* b = shader.reflection.find_binding(k_draw_resources[0].name);
    if (b == nullptr) {
        return fail(shader.path + " declares no g_cdlod block (import terrain_cdlod_draw)");
    }
    return b->set;
}

constexpr std::array<rhi::BindingRequest, 2> k_bounds_resources{{
    {"g_pages", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_bounds", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

// Index buffer of one patch: 16x16 quads over the 17x17 grid of
// cdlod_grid_vertex (lib/terrain_cdlod.slang).
[[nodiscard]] std::vector<std::uint16_t> patch_indices() {
    constexpr std::uint32_t n = terrain::cdlod_patch_quads;
    std::vector<std::uint16_t> idx;
    idx.reserve(static_cast<std::size_t>(n) * n * 6);
    const auto id = [](std::uint32_t x, std::uint32_t z) {
        return static_cast<std::uint16_t>(z * (n + 1) + x);
    };
    for (std::uint32_t z = 0; z < n; ++z) {
        for (std::uint32_t x = 0; x < n; ++x) {
            idx.insert(idx.end(), {id(x, z), id(x, z + 1), id(x + 1, z), id(x + 1, z),
                                   id(x, z + 1), id(x + 1, z + 1)});
        }
    }
    return idx;
}

[[nodiscard]] std::expected<rhi::GpuBuffer, core::Error>
storage_buffer(rhi::GpuAllocator& allocator, VkDeviceSize bytes, VkBufferUsageFlags extra,
               bool host) {
    const VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                     VK_BUFFER_USAGE_TRANSFER_SRC_BIT | extra;
    if (host) {
        return allocator.create_buffer(bytes, usage, VMA_MEMORY_USAGE_AUTO,
                                       VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                           VMA_ALLOCATION_CREATE_MAPPED_BIT);
    }
    return allocator.create_buffer(bytes, usage, VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
}

[[nodiscard]] std::array<glm::vec4, 6> planes_of(const glm::mat4& view_proj_rel) {
    return terrain::cdlod_frustum_planes(view_proj_rel);
}

} // namespace

TerrainCdlod::TerrainCdlod() = default;
TerrainCdlod::~TerrainCdlod() = default;
TerrainCdlod::TerrainCdlod(TerrainCdlod&&) noexcept = default;
TerrainCdlod& TerrainCdlod::operator=(TerrainCdlod&&) noexcept = default;

std::expected<TerrainCdlod, core::Error>
TerrainCdlod::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                     rhi::PipelineCache& cache, const rhi::TransferContext& transfer,
                     const std::string& cooked_shader_dir) {
    if (!device.non_uniform_image_indexing()) {
        return fail("the device lacks shaderSampledImageArrayNonUniformIndexing");
    }
    TerrainCdlod out;
    out.device_ = &device;
    out.db_fns_ = std::make_unique<rhi::DescriptorBufferFunctions>(
        rhi::DescriptorBufferFunctions::load(device.handle()));

    auto select = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir,
                                               "terrain_lod_select", k_select_resources, 0,
                                               "terrain lod select");
    if (!select) return std::unexpected(select.error());
    out.select_ = std::make_unique<detail::ComputeKernel>(std::move(*select));
    // Two entry points over one (identically defined) set layout: the
    // per-slot bounds descriptor binds with either pipeline.
    auto bounds = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir,
                                               "terrain_bounds", k_bounds_resources,
                                               sizeof(BoundsPush), "terrain bounds", "cells_main");
    if (!bounds) return std::unexpected(bounds.error());
    out.bounds_ = std::make_unique<detail::ComputeKernel>(std::move(*bounds));
    auto reduce = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir,
                                               "terrain_bounds", k_bounds_resources,
                                               sizeof(BoundsPush), "terrain bounds", "reduce_main");
    if (!reduce) return std::unexpected(reduce.error());
    out.bounds_reduce_ = std::make_unique<detail::ComputeKernel>(std::move(*reduce));

    // The CDLOD block's layout, as terrain.slang (its main reader) reflects
    // it; every pipeline that binds it is checked against its own shader at
    // creation.
    auto terrain = cache.load(cooked_shader_dir + "/terrain.spv");
    if (!terrain) return std::unexpected(terrain.error());
    auto block_set = draw_block_set(**terrain);
    if (!block_set) return std::unexpected(block_set.error());
    auto draw_bindings = rhi::reflected_bindings((*terrain)->reflection, k_draw_resources,
                                                 k_draw_stages, *block_set);
    if (!draw_bindings) return fail("draw block: " + draw_bindings.error().message);
    if ((*draw_bindings)[d_pages].count != gpu::max_pages) {
        return fail("g_cdlod.pages holds " + std::to_string((*draw_bindings)[d_pages].count) +
                    " pages, the page table " + std::to_string(gpu::max_pages));
    }
    static_assert(std::tuple_size_v<decltype(out.draw_slots_)> == d_count);
    for (std::size_t i = 0; i < d_count; ++i) out.draw_slots_[i] = (*draw_bindings)[i].binding;
    auto layout = rhi::DescriptorSetLayout::create(device, *out.db_fns_, *draw_bindings);
    if (!layout) return std::unexpected(layout.error());
    out.draw_layout_ = std::make_unique<rhi::DescriptorSetLayout>(std::move(*layout));

    const std::vector<std::uint16_t> indices = patch_indices();
    auto ib = rhi::upload_device_buffer(allocator, transfer, indices.data(),
                                        indices.size() * sizeof(std::uint16_t),
                                        VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    if (!ib) return std::unexpected(ib.error());
    out.indices_ = std::move(*ib);

    auto bb = storage_buffer(allocator,
                             VkDeviceSize{gpu::max_pages} * terrain::page_bounds_entries *
                                 sizeof(glm::vec2),
                             0, false);
    if (!bb) return std::unexpected(bb.error());
    out.bounds_buffer_ = std::move(*bb);

    // Unused array slots point at a 1x1 page (never sampled).
    const float zero = 0.0F;
    auto dummy = rhi::upload_device_image(allocator, transfer, &zero, sizeof(zero), {1, 1},
                                          VK_FORMAT_R32_SFLOAT);
    if (!dummy) return std::unexpected(dummy.error());
    out.dummy_image_ = std::move(*dummy);
    auto dview = rhi::create_image_view(device.handle(), out.dummy_image_.handle(),
                                        VK_FORMAT_R32_SFLOAT);
    if (!dview) return std::unexpected(dview.error());
    out.dummy_view_ = std::move(*dview);

    for (Slot& slot : out.ring_) {
        if (auto r = out.create_slot(allocator, slot); !r) return std::unexpected(r.error());
    }
    return out;
}

std::expected<void, core::Error> TerrainCdlod::create_slot(rhi::GpuAllocator& allocator,
                                                           Slot& slot) {
    const auto make = [&](rhi::GpuBuffer& b, VkDeviceSize bytes, VkBufferUsageFlags extra,
                          bool host) -> std::expected<void, core::Error> {
        auto created = storage_buffer(allocator, bytes, extra, host);
        if (!created) return std::unexpected(created.error());
        b = std::move(*created);
        return {};
    };
    const VkDeviceSize views = gpu::views;
    if (auto r = make(slot.frame, sizeof(gpu::FrameGpu), 0, true); !r) return r;
    if (auto r = make(slot.nodes, views * 2 * gpu::node_capacity * sizeof(glm::ivec4), 0, false); !r) {
        return r;
    }
    const VkDeviceSize patch_bytes = views * gpu::patch_capacity * sizeof(gpu::PatchGpu);
    if (auto r = make(slot.scratch, patch_bytes, 0, false); !r) return r;
    if (auto r = make(slot.patches, patch_bytes, 0, false); !r) return r;
    if (auto r = make(slot.draws, views * sizeof(gpu::ViewDrawsGpu),
                      VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, false);
        !r) {
        return r;
    }
    // Host-visible: patch_count() reads it back two frames later (1 KB).
    if (auto r = make(slot.offsets, views * sizeof(gpu::ViewOffsetsGpu), 0, true); !r) return r;
    auto sel = detail::make_descriptor(*device_, allocator, *db_fns_, *select_);
    if (!sel) return std::unexpected(sel.error());
    slot.select_set = std::move(*sel);
    auto bnd = detail::make_descriptor(*device_, allocator, *db_fns_, *bounds_);
    if (!bnd) return std::unexpected(bnd.error());
    slot.bounds_set = std::move(*bnd);
    auto draw = rhi::DescriptorBuffer::create(*device_, allocator, *db_fns_, *draw_layout_);
    if (!draw) return std::unexpected(draw.error());
    slot.draw_set = std::move(*draw);
    return {};
}

std::optional<std::uint32_t> TerrainCdlod::acquire_page(VkImageView view, glm::ivec2 origin,
                                                        float step, std::uint32_t resolution) {
    if (view == VK_NULL_HANDLE || resolution < 2 || step <= 0.0F) return std::nullopt;
    for (std::uint32_t i = 0; i < cdlod_page_slots; ++i) {
        Page& p = pages_[i];
        if (p.used || p.quarantine > 0) continue;
        p = Page{true, 0, true, view, origin, step, resolution};
        return i;
    }
    return std::nullopt;
}

void TerrainCdlod::release_page(std::uint32_t slot) {
    if (slot >= cdlod_page_slots || !pages_[slot].used) return;
    pages_[slot] = Page{};
    pages_[slot].quarantine = static_cast<int>(ring_.size()); // in-flight frames
}

bool TerrainCdlod::page_ready(std::uint32_t slot) const {
    return slot < cdlod_page_slots && pages_[slot].used &&
           (!pages_[slot].bounds_dirty || std::ranges::find(building_, slot) != building_.end());
}

std::uint32_t TerrainCdlod::free_pages() const {
    return static_cast<std::uint32_t>(std::ranges::count_if(
        pages_, [](const Page& p) { return !p.used && p.quarantine == 0; }));
}

void TerrainCdlod::begin_frame() {
    ring_index_ = (ring_index_ + 1) % static_cast<std::uint32_t>(ring_.size());
    for (Page& p : pages_) {
        if (p.quarantine > 0) --p.quarantine;
    }
    prepared_ = false;
    pick_builds();
}

void TerrainCdlod::pick_builds() {
    // Bounds of new pages build this frame (a few at a time, lowest slots
    // first); a page is usable from the frame its bounds are built in. Builds
    // already recorded (or of released pages) leave the list.
    std::erase_if(building_, [this](std::uint32_t slot) {
        return !pages_[slot].used || !pages_[slot].bounds_dirty;
    });
    for (std::uint32_t i = 0; i < cdlod_page_slots && building_.size() < k_bounds_per_frame; ++i) {
        if (pages_[i].used && pages_[i].bounds_dirty &&
            std::ranges::find(building_, i) == building_.end()) {
            building_.push_back(i);
        }
    }
}

glm::mat4 TerrainCdlod::relative(const glm::mat4& m, const glm::vec3& camera) {
    const glm::dmat4 t = glm::translate(glm::dmat4(1.0), glm::dvec3(camera));
    return glm::mat4(glm::dmat4(m) * t);
}

bool TerrainCdlod::prepare(const FrameDesc& desc) {
    prepared_ = false;
    Slot& s = ring_[ring_index_];
    pick_builds();
    const auto usable = [&](std::uint32_t slot) { return page_ready(slot); };

    auto* f = static_cast<gpu::FrameGpu*>(s.frame.mapped());
    std::memset(static_cast<void*>(f), 0, sizeof(gpu::FrameGpu));

    std::uint32_t far_count = 0;
    for (const std::uint32_t slot : desc.far_slots) {
        if (far_count >= gpu::max_far_levels || !usable(slot)) continue;
        f->far_pages[far_count++] = slot;
    }
    terrain::CdlodLevels levels = desc.levels;
    const bool far = levels.far_field && far_count > 0;
    if (!far) { // bounded world until the far field arrives
        levels.far_field = false;
        levels.top_level = levels.tile_level;
        far_count = 0;
    }

    // The frame's lattice: the camera's tile, in double.
    const double q = levels.quad_m;
    const auto qpt = static_cast<double>(levels.quads_per_tile);
    const glm::dvec2 eye_lattice((static_cast<double>(desc.camera.x) - desc.anchor.x) / q + qpt / 2.0,
                                 (static_cast<double>(desc.camera.z) - desc.anchor.z) / q + qpt / 2.0);
    const glm::ivec2 cam_tile(static_cast<int>(std::floor(eye_lattice.x / qpt)),
                              static_cast<int>(std::floor(eye_lattice.y / qpt)));
    const glm::ivec2 origin = cam_tile * levels.quads_per_tile;
    frame_origin_ = origin;

    gpu::HeaderGpu& h = f->header;
    h.origin = origin;
    h.eye = glm::vec2(eye_lattice - glm::dvec2(origin));
    h.eye_height = desc.camera.y - desc.anchor.y;
    h.quad_m = levels.quad_m;
    h.near_band = desc.near_band;
    h.far_band_fraction = desc.far_band_fraction;
    h.quads_per_tile = levels.quads_per_tile;
    h.far_count = far_count;
    h.tile_level = levels.tile_level;
    h.top_level = levels.top_level;
    h.grid_origin = cam_tile - static_cast<int>(gpu::tile_grid / 2);
    h.flags = far ? gpu::flag_far_field : 0U;
    h.view_distance = levels.view_distance_m;
    h.force_roots = far ? 0U : 1U;
    // R27.2: the far field curves with the atmosphere's planet (cdlod_curvature_drop).
    h.planet_radius = far ? terrain::cdlod_planet_radius_m : 0.0F;

    std::fill(f->tile_page.begin(), f->tile_page.end(), -1);
    std::vector<glm::ivec2> tile_coords;
    for (const NearTile& t : desc.tiles) {
        if (!usable(t.slot)) continue;
        const glm::ivec2 c = t.coord - h.grid_origin;
        if (c.x < 0 || c.y < 0 || c.x >= static_cast<int>(gpu::tile_grid) ||
            c.y >= static_cast<int>(gpu::tile_grid)) {
            continue;
        }
        const auto cell = static_cast<std::size_t>(c.y) * gpu::tile_grid + c.x;
        f->tile_page[cell] = static_cast<std::int32_t>(t.slot);
        f->tile_presence[cell] = far ? std::clamp(t.presence, 0.0F, 1.0F) : 1.0F;
        tile_coords.push_back(t.coord);
    }
    if (!far && tile_coords.empty()) {
        building_.clear(); // nothing records this frame: build them next time
        return false;
    }

    for (std::uint32_t i = 0; i < cdlod_page_slots; ++i) {
        const Page& p = pages_[i];
        gpu::PageGpu& g = f->pages[i];
        if (!p.used) continue;
        g.origin = p.origin;
        g.step = p.step;
        g.resolution = p.resolution;
        g.bounds_offset = i * terrain::page_bounds_entries;
        g.cell_texels = terrain::page_bounds_cell_texels(p.resolution);
        g.extent = p.step * static_cast<float>(p.resolution - 1);
        g.valid = usable(i) ? 1U : 0U;
    }
    for (std::uint32_t l = 0; l < gpu::max_levels; ++l) {
        f->lod[l] = glm::vec2(levels.range[l], levels.morph_start[l]);
    }

    terrain::CdlodView view;
    view.eye_lattice = glm::vec2(eye_lattice);
    view.eye_height = h.eye_height;
    view.planet_radius_m = h.planet_radius;
    const std::vector<terrain::CdlodNode> roots = terrain::cdlod_roots(levels, view, tile_coords);
    h.root_count = static_cast<std::uint32_t>(std::min<std::size_t>(roots.size(), gpu::max_roots));
    for (std::uint32_t i = 0; i < h.root_count; ++i) {
        f->roots[i] = glm::ivec4(roots[i].corner, static_cast<int>(roots[i].level), 0);
    }

    const auto cam_planes = planes_of(relative(desc.view_proj, desc.camera));
    std::copy(cam_planes.begin(), cam_planes.end(), f->planes.begin());
    views_ = 1;
    if (desc.shadow_cull_view_proj) {
        const auto sp = planes_of(relative(*desc.shadow_cull_view_proj, desc.camera));
        std::copy(sp.begin(), sp.end(), f->planes.begin() + 6);
        views_ = 2;
    }
    if (auto flushed = s.frame.flush(); !flushed) {
        building_.clear();
        return false;
    }
    write_sets(s);
    prepared_ = true;
    return true;
}

void TerrainCdlod::write_sets(Slot& s) {
    const VkDevice dev = device_->handle();
    const auto addr = [dev](const rhi::GpuBuffer& b) { return rhi::buffer_device_address(dev, b); };
    const auto& sl = select_->slots;
    s.select_set.write_storage_buffer(sl[s_frame], addr(s.frame), s.frame.size());
    s.select_set.write_storage_buffer(sl[s_bounds], addr(bounds_buffer_), bounds_buffer_.size());
    s.select_set.write_storage_buffer(sl[s_nodes], addr(s.nodes), s.nodes.size());
    s.select_set.write_storage_buffer(sl[s_scratch], addr(s.scratch), s.scratch.size());
    s.select_set.write_storage_buffer(sl[s_patches], addr(s.patches), s.patches.size());
    s.select_set.write_storage_buffer(sl[s_draws], addr(s.draws), s.draws.size());
    s.select_set.write_storage_buffer(sl[s_offsets], addr(s.offsets), s.offsets.size());

    for (std::uint32_t i = 0; i < cdlod_page_slots; ++i) {
        const VkImageView v = pages_[i].used ? pages_[i].view : dummy_view_.handle();
        s.bounds_set.write_sampled_image(bounds_->slots[0], v,
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, i);
        s.draw_set.write_sampled_image(draw_slots_[d_pages], v,
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, i);
    }
    s.bounds_set.write_storage_buffer(bounds_->slots[1], addr(bounds_buffer_),
                                      bounds_buffer_.size());
    s.draw_set.write_storage_buffer(draw_slots_[d_frame], addr(s.frame), s.frame.size());
    s.draw_set.write_storage_buffer(draw_slots_[d_patches], addr(s.patches), s.patches.size());
    s.draw_set.write_storage_buffer(draw_slots_[d_offsets], addr(s.offsets), s.offsets.size());
}

void TerrainCdlod::add_select(rhi::RenderGraph& graph) {
    if (!prepared_) return;
    Slot& s = ring_[ring_index_];
    const rhi::ResourceHandle bounds =
        graph.import_buffer("terrain_bounds", bounds_buffer_.handle(), bounds_buffer_.size());
    const rhi::ResourceHandle nodes = graph.import_buffer("terrain_nodes", s.nodes.handle(), s.nodes.size());
    const rhi::ResourceHandle scratch =
        graph.import_buffer("terrain_scratch", s.scratch.handle(), s.scratch.size());
    outputs_.patches = graph.import_buffer("terrain_patches", s.patches.handle(), s.patches.size());
    outputs_.draws = graph.import_buffer("terrain_draws", s.draws.handle(), s.draws.size());
    outputs_.offsets = graph.import_buffer("terrain_offsets", s.offsets.handle(), s.offsets.size());

    // A page released since begin_frame picked it has nothing to build.
    std::erase_if(building_, [this](std::uint32_t slot) { return !pages_[slot].used; });
    if (!building_.empty()) {
        for (const std::uint32_t slot : building_) pages_[slot].bounds_dirty = false;
        std::vector<BoundsPush> jobs;
        for (const std::uint32_t slot : building_) {
            const Page& p = pages_[slot];
            jobs.push_back({slot, p.resolution, terrain::page_bounds_cell_texels(p.resolution),
                            slot * terrain::page_bounds_entries});
        }
        graph.add_pass("terrain_bounds", rhi::PassType::compute)
            .writes(bounds, rhi::ResourceUsage::buffer_write_compute)
            .execute([this, &s, jobs](rhi::PassContext& ctx) {
                // Level 0 of every page, then the reductions (pages are disjoint).
                for (const BoundsPush& job : jobs) {
                    bounds_->dispatch(ctx.cmd(), s.bounds_set, &job, terrain::page_bounds_cells / 8,
                                      terrain::page_bounds_cells / 8, 1);
                }
                detail::memory_barrier(ctx.cmd(), VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                       VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                       VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                       VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                                           VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
                for (const BoundsPush& job : jobs) {
                    bounds_reduce_->dispatch(ctx.cmd(), s.bounds_set, &job, 1, 1, 1);
                }
            });
    }
    const std::uint32_t views = views_;
    graph.add_pass("terrain_lod_select", rhi::PassType::compute)
        .reads(bounds, rhi::ResourceUsage::buffer_read_compute)
        .writes(nodes, rhi::ResourceUsage::buffer_write_compute)
        .writes(scratch, rhi::ResourceUsage::buffer_write_compute)
        .writes(outputs_.patches, rhi::ResourceUsage::buffer_write_compute)
        .writes(outputs_.draws, rhi::ResourceUsage::buffer_write_compute)
        .writes(outputs_.offsets, rhi::ResourceUsage::buffer_write_compute)
        .execute([this, &s, views](rhi::PassContext& ctx) {
            select_->dispatch(ctx.cmd(), s.select_set, nullptr, views, 1, 1);
        });
}

std::expected<std::vector<VkDescriptorSetLayout>, core::Error>
TerrainCdlod::pipeline_set_layouts(const rhi::LoadedShader& shader,
                                   const rhi::DescriptorSetLayout& own,
                                   std::uint32_t& draw_set) const {
    auto set = draw_block_set(shader);
    if (!set) return std::unexpected(set.error());
    if (*set > 1) {
        return fail(shader.path + ": the g_cdlod block is in set " + std::to_string(*set) +
                    " (expected 0, or 1 after the shader's own set)");
    }
    draw_set = *set;
    std::vector<VkDescriptorSetLayout> out;
    if (*set == 1) out.push_back(own.handle());
    out.push_back(draw_layout_->handle());
    return out;
}

void TerrainCdlod::bind(VkCommandBuffer cmd, VkPipelineLayout layout, std::uint32_t draw_set,
                        const rhi::DescriptorBuffer* set0, VkPipelineBindPoint bind_point) const {
    const rhi::DescriptorBuffer* draw = &ring_[ring_index_].draw_set;
    if (draw_set == 0 || set0 == nullptr) {
        rhi::DescriptorBuffer::bind_sets(cmd, bind_point, layout, draw_set, {&draw, 1});
    } else {
        const std::array<const rhi::DescriptorBuffer*, 2> sets{set0, draw};
        rhi::DescriptorBuffer::bind_sets(cmd, bind_point, layout, 0, sets);
    }
    vkCmdBindIndexBuffer(cmd, indices_.handle(), 0, VK_INDEX_TYPE_UINT16);
}

void TerrainCdlod::draw(VkCommandBuffer cmd, std::uint32_t view, std::uint32_t bucket) const {
    const VkDeviceSize offset =
        VkDeviceSize{view} * sizeof(gpu::ViewDrawsGpu) + VkDeviceSize{bucket} * sizeof(gpu::DrawCommandGpu);
    // A plain indirect draw: one command per bucket, no count needed. A
    // driver whose count-draw state leaks into later plain indirect draws
    // (lavapipe) has drawIndirectCount withheld engine-wide
    // (rhi::indirect_count_state_is_per_draw), so nothing records count
    // draws before this one there.
    vkCmdDrawIndexedIndirect(cmd, ring_[ring_index_].draws.handle(), offset, 1,
                             sizeof(gpu::DrawCommandGpu));
}

std::optional<std::uint32_t> TerrainCdlod::patch_count() const {
    // The oldest ring slot: its frame has completed (frames in flight < ring size).
    const Slot& s = ring_[(ring_index_ + 1) % ring_.size()];
    if (s.offsets.mapped() == nullptr || !s.offsets.invalidate_mapped()) return std::nullopt;
    gpu::ViewOffsetsGpu out{};
    std::memcpy(&out, s.offsets.mapped(), sizeof(out));
    return out.total;
}

const rhi::GpuBuffer& TerrainCdlod::patches_buffer() const { return ring_[ring_index_].patches; }
const rhi::GpuBuffer& TerrainCdlod::offsets_buffer() const { return ring_[ring_index_].offsets; }

} // namespace engine::renderer
