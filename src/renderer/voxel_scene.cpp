// VoxelTracer's voxel scene (R15.1): creation, placement and the
// voxelisation passes (gi_voxelize, gi_voxelize_terrain, gi_voxel_resolve).
// The probe rays are in voxel_tracer.cpp.

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/core/profile.hpp"
#include "engine/core/xxhash64.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "voxel_tracer_impl.hpp"

namespace engine::renderer {

namespace {

using detail::ComputeKernel;
using detail::groups_of;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"gi voxel tracer: " + std::move(what)});
}

constexpr VkImageLayout k_ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
constexpr VkImageLayout k_general = VK_IMAGE_LAYOUT_GENERAL;
constexpr std::uint32_t k_accum_stride_bytes = 25 * 4; // VOXEL_ACCUM_STRIDE uints
constexpr std::uint32_t k_terrain_slots = gi_terrain_tiles;
constexpr std::uint32_t k_no_texture = 0xffffffffU;

enum VoxelizeSlot : std::uint8_t { v_voxels, v_accum, v_textures, v_sampler };
constexpr std::array<rhi::BindingRequest, 4> k_voxelize{{
    {"g_voxels", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_accum", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_textures", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
}};
enum TerrainSlot : std::uint8_t { h_voxels, h_accum, h_heights, h_sampler };
constexpr std::array<rhi::BindingRequest, 4> k_terrain{{
    {"g_voxels", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_accum", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_heights", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
}};
enum ResolveSlot : std::uint8_t {
    r_voxels, r_accum, r_albedo, r_normals, r_emission, r_positions, r_planes
};
constexpr std::array<rhi::BindingRequest, 7> k_resolve{{
    {"g_voxels", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_accum", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_albedo", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_normals", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_emission", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_positions", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_planes", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};

// Mirrors VoxelizePush in gi_voxelize.slang (48 bytes).
struct VoxelizePush {
    VkDeviceAddress vertices = 0;
    VkDeviceAddress indices = 0;
    VkDeviceAddress instances = 0; // the draw's first instance
    VkDeviceAddress material = 0;
    std::uint32_t   first_index = 0;
    std::uint32_t   triangle_count = 0;
    std::uint32_t   texture = k_no_texture;
    std::uint32_t   level = 0; // the voxel cascade level this dispatch fills
};
static_assert(sizeof(VoxelizePush) == 48, "must match gi_voxelize.slang VoxelizePush");

// Mirrors TerrainVoxelizePush in gi_voxelize_terrain.slang (48 bytes).
struct TerrainVoxelizePush {
    glm::vec2     origin_xz{0.0F};
    float         size_m = 0.0F;
    float         base_y = 0.0F;
    glm::ivec2    first{0};
    glm::uvec2    count{0};
    std::uint32_t tile = 0;
    std::uint32_t level = 0; // the voxel cascade level this dispatch fills
    std::uint32_t pad[2]{};
};

// Mirrors ResolvePush in gi_voxel_resolve.slang.
struct ResolvePush {
    std::uint32_t level = 0;
    std::uint32_t pad[3]{};
};
static_assert(sizeof(TerrainVoxelizePush) == 48, "must match gi_voxelize_terrain.slang");

struct MeshDispatch {
    VoxelizePush  push;
    std::uint32_t instance_count = 0;
    std::uint32_t level_mask = 0; // levels whose rebuilt region it touches
};

struct TerrainDispatch {
    TerrainVoxelizePush push;
};

// FNV-1a over the bytes of `v`.
template <typename T>
void hash_bytes(std::uint64_t& h, const T& v) {
    const auto bytes = std::as_bytes(std::span(&v, 1));
    for (const std::byte b : bytes) {
        h ^= static_cast<std::uint64_t>(b);
        h *= 1099511628211ULL;
    }
}

// What a change of re-voxelises the whole volume: its placement, the
// terrain and the terrain albedo.
std::uint64_t base_signature(const VoxelVolume& volume, const VoxelSceneInputs& in) {
    std::uint64_t h = 14695981039346656037ULL;
    hash_bytes(h, volume.base);
    hash_bytes(h, volume.dims);
    hash_bytes(h, volume.voxel_size);
    hash_bytes(h, in.terrain_albedo);
    for (const TerrainHeightTile& t : in.terrain) {
        hash_bytes(h, t.view);
        hash_bytes(h, t.origin_xz);
        hash_bytes(h, t.size_m);
        hash_bytes(h, t.base_y);
    }
    return h;
}

// World-space bounds of `mesh` under `model`.
void grow_bounds(glm::vec3& lo, glm::vec3& hi, const asset::Aabb& b, const glm::mat4& model) {
    for (int k = 0; k < 8; ++k) {
        const glm::vec3 corner((k & 1) != 0 ? b.max.x : b.min.x, (k & 2) != 0 ? b.max.y : b.min.y,
                               (k & 4) != 0 ? b.max.z : b.min.z);
        const glm::vec3 p = glm::vec3(model * glm::vec4(corner, 1.0F));
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
}

// Skinned meshes deform past their bind-pose bounds: their region grows by
// this share of the bounds' extent on every side.
constexpr float k_skinned_bounds_growth = 0.5F;

// A batch's identity, transforms and world bounds, computed once a frame
// (the levels differ only in the voxels the bounds touch).
struct Footprint {
    std::uint64_t key = 0;
    std::uint64_t hash = 0;
    bool          skinned = false;
    glm::vec3     lo{1e30F};
    glm::vec3     hi{-1e30F};
};

Footprint footprint(const InstancedDraw& d, const InstancedDrawList& list) {
    Footprint f;
    std::uint64_t key = 14695981039346656037ULL;
    hash_bytes(key, d.mesh);
    hash_bytes(key, d.material);
    hash_bytes(key, d.skinned_vertices);
    f.key = key;
    const std::size_t first = std::min<std::size_t>(d.first_instance, list.instances.size());
    const std::size_t count = std::min<std::size_t>(d.instance_count, list.instances.size() - first);
    const std::span<const InstanceData> instances(list.instances.data() + first, count);
    // Thousands of placements a frame: xxhash64 over the instance records.
    f.hash = core::xxhash64(std::as_bytes(instances), key);
    if (d.mesh != nullptr) {
        for (const InstanceData& inst : instances) grow_bounds(f.lo, f.hi, d.mesh->bounds, inst.model);
    }
    f.skinned = d.skinned_vertices != VK_NULL_HANDLE;
    if (f.skinned) {
        const glm::vec3 grow = (f.hi - f.lo) * k_skinned_bounds_growth;
        f.lo -= grow;
        f.hi += grow;
    }
    return f;
}

// One (mesh, material) batch as the last voxelisation of a level saw it.
VoxelTracer::Impl::Batch batch_record(const Footprint& f, const VoxelVolume& volume) {
    VoxelTracer::Impl::Batch r;
    r.key = f.key;
    r.hash = f.hash;
    r.skinned = f.skinned;
    // One voxel of margin: conservative voxelisation reaches into it.
    r.region = f.lo.x <= f.hi.x ? region_of_box(volume, f.lo, f.hi, 1) : VoxelRegion{};
    return r;
}

// The voxels to rebuild: the old and new regions of every batch that
// appeared, disappeared, moved or deforms (skinned). Batches are matched by
// key and occurrence: several draws can share a (mesh, material, skinned)
// key (InstancedMesh buckets split by LOD bias, an entity draw beside an
// InstancedMesh of the same mesh), and the n-th of a key this frame is
// compared with the n-th of the last voxelisation, so none reads as new.
VoxelRegion dirty_region(const std::vector<VoxelTracer::Impl::Batch>& before,
                         const std::vector<VoxelTracer::Impl::Batch>& now) {
    struct Slots {
        std::vector<const VoxelTracer::Impl::Batch*> batches;
        std::size_t matched = 0;
    };
    std::unordered_map<std::uint64_t, Slots> old;
    for (const auto& b : before) old[b.key].batches.push_back(&b);
    VoxelRegion dirty;
    for (const auto& b : now) {
        const auto it = old.find(b.key);
        if (it == old.end() || it->second.matched >= it->second.batches.size()) {
            dirty = region_union(dirty, b.region);
            continue;
        }
        const VoxelTracer::Impl::Batch& was = *it->second.batches[it->second.matched++];
        if (was.hash != b.hash || b.skinned) {
            dirty = region_union(dirty, region_union(was.region, b.region));
        }
    }
    // Batches of the last voxelisation with no counterpart now: removed.
    for (const auto& [key, slots] : old) {
        for (std::size_t i = slots.matched; i < slots.batches.size(); ++i) {
            dirty = region_union(dirty, slots.batches[i]->region);
        }
    }
    return dirty;
}

[[nodiscard]] bool overlaps(const VoxelRegion& a, const VoxelRegion& b) {
    return !a.empty() && !b.empty() && glm::all(glm::lessThanEqual(a.lo, b.hi)) &&
           glm::all(glm::lessThanEqual(b.lo, a.hi));
}

} // namespace

VoxelTracer::VoxelTracer() = default;
VoxelTracer::~VoxelTracer() = default;

std::uint64_t VoxelTracer::voxelisations() const { return impl_->voxelisation_count; }
VoxelRegion VoxelTracer::last_region(int level) const {
    return impl_->level[static_cast<std::size_t>(std::clamp(level, 0, k_max_cascades - 1))]
        .last_region;
}
float VoxelTracer::hit_distance_error() const {
    return impl_ ? impl_->hit_error_spacings : 0.0F;
}

const rhi::GpuImage* VoxelTracer::albedo_volume() const {
    return impl_ && impl_->albedo.valid() ? &impl_->albedo.image : nullptr;
}

const VoxelVolume& VoxelTracer::volume(int level) const {
    return impl_->level[static_cast<std::size_t>(std::clamp(level, 0, k_max_cascades - 1))].volume;
}

std::expected<std::unique_ptr<VoxelTracer>, core::Error>
VoxelTracer::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                    rhi::PipelineCache& cache, const std::string& cooked_shader_dir,
                    std::uint32_t frames_in_flight) {
    auto out = std::make_unique<VoxelTracer>();
    out->impl_ = std::make_unique<Impl>();
    Impl& s = *out->impl_;
    s.device = &device;
    s.allocator = &allocator;
    s.fns = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!s.fns.valid()) return fail("descriptor buffer functions unavailable");
    const auto build = [&](ComputeKernel& k, const char* shader,
                           std::span<const rhi::BindingRequest> req,
                           std::uint32_t push) -> std::expected<void, core::Error> {
        auto built = detail::build_compute_kernel(device, s.fns, cache, cooked_shader_dir, shader,
                                                  req, push, "gi voxel tracer");
        if (!built) return std::unexpected(built.error());
        k = std::move(*built);
        return {};
    };
    if (auto r = build(s.voxelize, "gi_voxelize", k_voxelize, sizeof(VoxelizePush)); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build(s.terrain, "gi_voxelize_terrain", k_terrain, sizeof(TerrainVoxelizePush));
        !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build(s.resolve, "gi_voxel_resolve", k_resolve, sizeof(ResolvePush)); !r) {
        return std::unexpected(r.error());
    }
    if (auto r = build_voxel_trace_kernel(s, cache, cooked_shader_dir); !r) {
        return std::unexpected(r.error());
    }
    auto texture_sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::repeat);
    if (!texture_sampler) return std::unexpected(texture_sampler.error());
    s.texture_sampler = std::move(*texture_sampler);
    auto clamp_sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::clamp_to_edge);
    if (!clamp_sampler) return std::unexpected(clamp_sampler.error());
    s.clamp_sampler = std::move(*clamp_sampler);
    auto empty = EmptyLightClusters::create(device, allocator);
    if (!empty) return std::unexpected(empty.error());
    s.empty_lights = std::move(*empty);
    auto fallback = IblMaps::create_fallback(device, allocator);
    if (!fallback) return std::unexpected(fallback.error());
    s.fallback_ibl = std::move(*fallback);

    const auto constants = [&](VkDeviceSize bytes, rhi::GpuBuffer& buf,
                               VkDeviceAddress& address) -> std::expected<void, core::Error> {
        auto b = allocator.create_buffer(
            bytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT);
        if (!b) return std::unexpected(b.error());
        buf = std::move(*b);
        address = rhi::buffer_device_address(device.handle(), buf);
        return {};
    };
    s.slots.resize(std::max(frames_in_flight, 1U));
    for (Impl::FrameSlot& slot : s.slots) {
        if (auto r = constants(sizeof(GpuVoxelCascade), slot.voxel_constants, slot.voxel_address);
            !r) {
            return std::unexpected(r.error());
        }
        if (auto r = constants(sizeof(GiTraceConstants), slot.trace_constants, slot.trace_address);
            !r) {
            return std::unexpected(r.error());
        }
        auto v = detail::make_descriptor(device, allocator, s.fns, s.voxelize);
        auto t = detail::make_descriptor(device, allocator, s.fns, s.terrain);
        auto r = detail::make_descriptor(device, allocator, s.fns, s.resolve);
        auto tr = detail::make_descriptor(device, allocator, s.fns, s.trace);
        if (!v || !t || !r || !tr) return fail("descriptor creation failed");
        slot.voxelize = std::move(*v);
        slot.terrain = std::move(*t);
        slot.resolve = std::move(*r);
        slot.trace = std::move(*tr);
        slot.voxelize.write_uniform_buffer(s.voxelize.slots[v_voxels], slot.voxel_address,
                                           sizeof(GpuVoxelCascade));
        slot.voxelize.write_sampler(s.voxelize.slots[v_sampler], s.texture_sampler.handle());
        slot.terrain.write_uniform_buffer(s.terrain.slots[h_voxels], slot.voxel_address,
                                          sizeof(GpuVoxelCascade));
        slot.terrain.write_sampler(s.terrain.slots[h_sampler], s.clamp_sampler.handle());
        slot.resolve.write_uniform_buffer(s.resolve.slots[r_voxels], slot.voxel_address,
                                          sizeof(GpuVoxelCascade));
        // Every texture / height slot starts at a valid (never sampled) view.
        const VkImageView stand_in = s.fallback_ibl.views().brdf_lut;
        for (std::uint32_t i = 0; i < gi_voxel_texture_slots; ++i) {
            slot.voxelize.write_sampled_image(s.voxelize.slots[v_textures], stand_in, k_ro, i);
        }
        for (std::uint32_t i = 0; i < k_terrain_slots; ++i) {
            slot.terrain.write_sampled_image(s.terrain.slots[h_heights], stand_in, k_ro, i);
        }
    }
    return out;
}

std::expected<void, core::Error> VoxelTracer::Impl::ensure(const glm::ivec3& d, int l) {
    if (d == dims && l == levels && albedo.valid()) return {};
    // Frames in flight may still read the old volume (a grid-size change is a
    // rare, user-driven event).
    if (albedo.valid()) vkDeviceWaitIdle(device->handle());
    const VkDevice vk = device->handle();
    const VkExtent3D extent{static_cast<std::uint32_t>(d.x), static_cast<std::uint32_t>(d.y),
                            static_cast<std::uint32_t>(d.z * l)};
    auto a = detail::TrackedImage::create(vk, *allocator, gi_voxel_albedo_format, extent);
    if (!a) return std::unexpected(a.error());
    auto n = detail::TrackedImage::create(vk, *allocator, gi_voxel_normal_format, extent);
    if (!n) return std::unexpected(n.error());
    auto e = detail::TrackedImage::create(vk, *allocator, gi_voxel_emission_format, extent);
    if (!e) return std::unexpected(e.error());
    auto q = detail::TrackedImage::create(vk, *allocator, gi_voxel_position_format, extent);
    if (!q) return std::unexpected(q.error());
    // Two texels per voxel along x (gi_voxels.slang's voxel_planes_texel).
    const VkExtent3D planes_extent{extent.width * 2, extent.height, extent.depth};
    auto pl = detail::TrackedImage::create(vk, *allocator, gi_voxel_planes_format, planes_extent);
    if (!pl) return std::unexpected(pl.error());
    const VkDeviceSize bytes = VkDeviceSize{k_accum_stride_bytes} * static_cast<VkDeviceSize>(d.x) *
                               static_cast<VkDeviceSize>(d.y) * static_cast<VkDeviceSize>(d.z);
    auto buf = allocator->create_buffer(bytes,
                                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                            VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                        VMA_MEMORY_USAGE_AUTO);
    if (!buf) return std::unexpected(buf.error());
    albedo = std::move(*a);
    normals = std::move(*n);
    emission = std::move(*e);
    positions = std::move(*q);
    planes = std::move(*pl);
    accum = std::move(*buf);
    accum_address = rhi::buffer_device_address(vk, accum);
    accum_bytes = bytes;
    accum_zeroed = false;
    dims = d;
    levels = l;
    for (Level& lv : level) lv = Level{};
    return {};
}

std::expected<void, core::Error> VoxelTracer::prepare(rhi::RenderGraph& graph,
                                                      std::uint32_t slot_index,
                                                      const ProbeCascade& cascade,
                                                      const VoxelSceneInputs& in) {
    if (!impl_) return fail("not created");
    Impl& s = *impl_;
    QUAT_ZONE_N("gi_voxel_scene");
    if (slot_index >= s.slots.size()) return fail("frame slot out of range");
    // One voxel level per probe level: the same dims, twice the voxel size
    // and extent per level. (Placed after ensure(), which resets the levels
    // when it reallocates.)
    if (auto r = s.ensure(voxel_volume_for(cascade.finest()).dims, cascade.count); !r) {
        return std::unexpected(r.error());
    }
    for (int l = 0; l < cascade.count; ++l) {
        const auto i = static_cast<std::size_t>(l);
        s.level[i].volume = voxel_volume_for(cascade.levels[i]);
    }
    // Voxel size and probe spacing both double per level: one ratio.
    s.hit_error_spacings = 0.5F * s.level[0].volume.voxel_size / cascade.finest().spacing;
    Impl::FrameSlot& slot = s.slots[slot_index];

    s.h_albedo = s.albedo.import(graph, "gi_voxel_albedo", false);
    s.h_normals = s.normals.import(graph, "gi_voxel_normals", false);
    s.h_emission = s.emission.import(graph, "gi_voxel_emission", false);
    s.h_positions = s.positions.import(graph, "gi_voxel_positions", false);
    s.h_planes = s.planes.import(graph, "gi_voxel_planes", false);
    // Every tile (up to the slots) for the far terrain march, whether or not
    // it reaches into the voxel volume.
    s.terrain_tiles.clear();
    for (const TerrainHeightTile& t : in.terrain) {
        if (t.view == VK_NULL_HANDLE || !(t.size_m > 0.0F)) continue;
        if (s.terrain_tiles.size() >= gi_terrain_tiles) break;
        s.terrain_tiles.push_back(GiTerrainTile{t.view, glm::vec4(t.origin_xz, t.size_m, t.base_y)});
    }
    // What to rebuild, per level: everything when its volume or the terrain
    // changed, else only the region around the draws that changed (a moving
    // object re-voxelises its old and new footprint, not the whole volume).
    std::vector<Footprint> footprints;
    if (in.draws != nullptr) {
        footprints.reserve(in.draws->draws.size());
        for (const InstancedDraw& d : in.draws->draws) footprints.push_back(footprint(d, *in.draws));
    }
    std::array<VoxelRegion, k_max_cascades> clips{};
    bool any = false;
    for (int l = 0; l < s.levels; ++l) {
        Impl::Level& lv = s.level[static_cast<std::size_t>(l)];
        const std::uint64_t whole = base_signature(lv.volume, in);
        std::vector<Impl::Batch> batches;
        batches.reserve(footprints.size());
        for (const Footprint& f : footprints) batches.push_back(batch_record(f, lv.volume));
        const bool full = !lv.voxelised || whole != lv.signature;
        const VoxelRegion clip = full ? full_region(lv.volume) : dirty_region(lv.batches, batches);
        lv.batches = std::move(batches);
        lv.signature = whole;
        lv.voxelised = true;
        lv.last_region = clip;
        clips[static_cast<std::size_t>(l)] = clip;
        any = any || !clip.empty();
    }
    GpuVoxelCascade vc;
    vc.info = {s.levels, 0, 0, 0};
    for (int l = 0; l < s.levels; ++l) {
        const auto i = static_cast<std::size_t>(l);
        vc.levels[i] = make_gpu_voxel_scene(s.level[i].volume, in.terrain_albedo, clips[i],
                                            l * s.dims.z);
    }
    std::memcpy(slot.voxel_constants.mapped(), &vc, sizeof(vc));
    if (auto f = slot.voxel_constants.flush(0, sizeof(vc)); !f) return std::unexpected(f.error());
    if (!any) return {};

    // The draws: one dispatch per (mesh, material) batch with addressable
    // buffers and per level that needs it; base-colour textures get array
    // slots in first-use order (the same for every level: the passes share
    // the descriptors, only the level push constant differs).
    std::vector<MeshDispatch> meshes;
    std::vector<VkImageView>  textures;
    std::unordered_map<VkImageView, std::uint32_t> texture_slot;
    if (in.draws != nullptr && !in.draws->instances.empty()) {
        auto instances = slot.instances.upload(*s.device, *s.allocator, in.draws->instances);
        if (!instances) return std::unexpected(instances.error());
        for (std::size_t di = 0; di < in.draws->draws.size(); ++di) {
            const InstancedDraw& d = in.draws->draws[di];
            const asset::MeshAsset* mesh = d.mesh;
            const asset::MaterialAsset* mat = d.material;
            if (mesh == nullptr || mat == nullptr || !mat->valid() || d.instance_count == 0 ||
                mesh->index_address == 0 || mesh->index_count < 3) {
                continue;
            }
            std::uint32_t level_mask = 0;
            for (int l = 0; l < s.levels; ++l) {
                const auto i = static_cast<std::size_t>(l);
                if (overlaps(s.level[i].batches[di].region, clips[i])) level_mask |= 1U << l;
            }
            if (level_mask == 0) continue;
            // Skinned draws read this frame's skinned vertices (the skinning
            // pass runs before the graph and its barrier covers compute).
            VkDeviceAddress vertices = mesh->vertex_address;
            if (d.skinned_vertices != VK_NULL_HANDLE) {
                VkBufferDeviceAddressInfo info{};
                info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
                info.buffer = d.skinned_vertices;
                vertices = vkGetBufferDeviceAddress(s.device->handle(), &info);
            }
            if (vertices == 0) continue;
            MeshDispatch md;
            md.push.vertices = vertices;
            md.push.indices = mesh->index_address;
            md.push.instances =
                *instances + VkDeviceAddress{d.first_instance} * sizeof(InstanceData);
            md.push.material = mat->param_address;
            md.push.first_index = 0;
            md.push.triangle_count = mesh->index_count / 3;
            const asset::AssetHandle<asset::TextureAsset>& tex = mat->textures.base_color;
            if (tex.valid() && tex.is_loaded() && tex->valid()) {
                const VkImageView view = tex->view.handle();
                auto it = texture_slot.find(view);
                if (it != texture_slot.end()) {
                    md.push.texture = it->second;
                } else if (textures.size() < gi_voxel_texture_slots) {
                    md.push.texture = static_cast<std::uint32_t>(textures.size());
                    texture_slot.emplace(view, md.push.texture);
                    textures.push_back(view);
                }
            }
            md.instance_count = d.instance_count;
            md.level_mask = level_mask;
            meshes.push_back(md);
        }
    }
    // Terrain tiles, each dispatched per level over the columns of its
    // rebuilt region that the tile covers.
    std::vector<TerrainDispatch> tiles;
    std::vector<VkImageView>     tile_views;
    for (const TerrainHeightTile& t : in.terrain) {
        if (t.view == VK_NULL_HANDLE || !(t.size_m > 0.0F) || t.resolution == 0) continue;
        bool used = false;
        for (int l = 0; l < s.levels; ++l) {
            const auto i = static_cast<std::size_t>(l);
            const VoxelVolume& vol = s.level[i].volume;
            const VoxelRegion& clip = clips[i];
            if (clip.empty()) continue;
            const glm::vec3 lo = vol.min_corner();
            const float vs = vol.voxel_size;
            const glm::ivec2 c0 =
                glm::max(glm::ivec2(glm::floor((t.origin_xz - glm::vec2(lo.x, lo.z)) / vs)),
                         glm::ivec2(clip.lo.x, clip.lo.z));
            const glm::ivec2 c1 = glm::min(
                glm::ivec2(glm::ceil((t.origin_xz + t.size_m - glm::vec2(lo.x, lo.z)) / vs)),
                glm::ivec2(clip.hi.x + 1, clip.hi.z + 1));
            if (c0.x >= c1.x || c0.y >= c1.y) continue;
            if (t.base_y + t.max_height < lo.y ||
                t.base_y + t.min_height > lo.y + static_cast<float>(vol.dims.y) * vs) {
                continue;
            }
            if (!used && tile_views.size() >= k_terrain_slots) break; // a vast terrain: open issue
            used = true;
            TerrainDispatch td;
            td.push.origin_xz = t.origin_xz;
            td.push.size_m = t.size_m;
            td.push.base_y = t.base_y;
            td.push.first = c0;
            td.push.count = glm::uvec2(c1 - c0);
            td.push.tile = static_cast<std::uint32_t>(tile_views.size());
            td.push.level = static_cast<std::uint32_t>(l);
            tiles.push_back(td);
        }
        if (used) tile_views.push_back(t.view);
    }

    const rhi::ResourceHandle accum = graph.import_buffer(
        "gi_voxel_accum", s.accum.handle(), s.accum_bytes, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    Impl* impl = &s;
    Impl::FrameSlot* fs = &slot;
    const rhi::ResourceHandle h_albedo = s.h_albedo;
    const rhi::ResourceHandle h_normals = s.h_normals;
    const rhi::ResourceHandle h_emission = s.h_emission;
    const rhi::ResourceHandle h_positions = s.h_positions;
    const rhi::ResourceHandle h_planes = s.h_planes;
    // First use: the records start at zero (the resolve re-zeroes them after
    // every voxelisation). A transfer pass, so the graph orders the fill
    // before the atomics with an ALL_TRANSFER barrier: vkCmdFillBuffer is a
    // transfer command (the validation layer counts it a copy-stage write),
    // which a barrier from CLEAR_BIT alone may not wait for.
    if (!s.accum_zeroed) {
        graph.add_pass("gi_voxel_accum_reset", rhi::PassType::transfer)
            .writes(accum, rhi::ResourceUsage::transfer_dst)
            .execute([accum](rhi::PassContext& ctx) {
                vkCmdFillBuffer(ctx.cmd(), ctx.resolve(accum).buffer, 0, VK_WHOLE_SIZE, 0);
            });
    }
    // The levels voxelise one after another through the shared accumulation
    // buffer: voxelise level l, resolve it (which re-zeroes the records),
    // then the next level.
    for (int l = 0; l < s.levels; ++l) {
        const VoxelRegion clip = clips[static_cast<std::size_t>(l)];
        if (clip.empty()) continue;
        const auto level = static_cast<std::uint32_t>(l);
        graph.add_pass("gi_voxelize", rhi::PassType::compute)
            .writes(accum, rhi::ResourceUsage::buffer_write_compute)
            .execute([impl, fs, level, meshes, textures, tiles, tile_views](rhi::PassContext& ctx) {
                const VkCommandBuffer cmd = ctx.cmd();
                if (!meshes.empty()) {
                    rhi::DescriptorBuffer& d = fs->voxelize;
                    const auto& k = impl->voxelize.slots;
                    d.write_storage_buffer(k[v_accum], impl->accum_address, impl->accum_bytes);
                    for (std::size_t i = 0; i < textures.size(); ++i) {
                        d.write_sampled_image(k[v_textures], textures[i], k_ro,
                                              static_cast<std::uint32_t>(i));
                    }
                    // Triangles run along x (64 per group) and instances
                    // along y, each in chunks of the guaranteed dispatch
                    // limit (65535 groups: meshes past ~4.19 M triangles).
                    constexpr std::uint32_t k_max_groups = 65535;
                    constexpr std::uint32_t k_max_triangles = k_max_groups * 64;
                    for (const MeshDispatch& m : meshes) {
                        if ((m.level_mask & (1U << level)) == 0) continue;
                        for (std::uint32_t tri = 0; tri < m.push.triangle_count;
                             tri += k_max_triangles) {
                            for (std::uint32_t first = 0; first < m.instance_count;
                                 first += k_max_groups) {
                                VoxelizePush push = m.push;
                                push.level = level;
                                push.first_index += tri * 3;
                                push.triangle_count =
                                    std::min(m.push.triangle_count - tri, k_max_triangles);
                                push.instances += VkDeviceAddress{first} * sizeof(InstanceData);
                                impl->voxelize.dispatch(
                                    cmd, d, &push, groups_of(push.triangle_count, 64),
                                    std::min(m.instance_count - first, k_max_groups), 1);
                            }
                        }
                    }
                }
                if (!tiles.empty()) {
                    rhi::DescriptorBuffer& d = fs->terrain;
                    const auto& k = impl->terrain.slots;
                    d.write_storage_buffer(k[h_accum], impl->accum_address, impl->accum_bytes);
                    for (std::size_t i = 0; i < tile_views.size(); ++i) {
                        d.write_sampled_image(k[h_heights], tile_views[i], k_ro,
                                              static_cast<std::uint32_t>(i));
                    }
                    for (const TerrainDispatch& t : tiles) {
                        if (t.push.level != level) continue;
                        impl->terrain.dispatch(cmd, d, &t.push, groups_of(t.push.count.x),
                                               groups_of(t.push.count.y), 1);
                    }
                }
            });
        // Only the rebuilt region resolves (the shader offsets by clip_lo).
        const glm::uvec3 extent(clip.size());
        const glm::uvec3 groups(groups_of(extent.x, 4), groups_of(extent.y, 4),
                                groups_of(extent.z, 4));
        graph.add_pass("gi_voxel_resolve", rhi::PassType::compute)
            .writes(accum, rhi::ResourceUsage::buffer_write_compute)
            .writes(h_albedo, rhi::ResourceUsage::storage_write)
            .writes(h_normals, rhi::ResourceUsage::storage_write)
            .writes(h_emission, rhi::ResourceUsage::storage_write)
            .writes(h_positions, rhi::ResourceUsage::storage_write)
            .writes(h_planes, rhi::ResourceUsage::storage_write)
            .execute([impl, fs, h_albedo, h_normals, h_emission, h_positions, h_planes, groups,
                      level](rhi::PassContext& ctx) {
                rhi::DescriptorBuffer& d = fs->resolve;
                const auto& k = impl->resolve.slots;
                d.write_storage_buffer(k[r_accum], impl->accum_address, impl->accum_bytes);
                d.write_storage_image(k[r_albedo], ctx.resolve(h_albedo).view, k_general);
                d.write_storage_image(k[r_normals], ctx.resolve(h_normals).view, k_general);
                d.write_storage_image(k[r_emission], ctx.resolve(h_emission).view, k_general);
                d.write_storage_image(k[r_positions], ctx.resolve(h_positions).view, k_general);
                d.write_storage_image(k[r_planes], ctx.resolve(h_planes).view, k_general);
                ResolvePush push;
                push.level = level;
                impl->resolve.dispatch(ctx.cmd(), d, &push, groups.x, groups.y, groups.z);
            });
    }
    s.accum_zeroed = true;
    ++s.voxelisation_count;
    return {};
}

} // namespace engine::renderer
