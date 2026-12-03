#include "voxel_scene_changes.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_map>

#include "engine/asset/mesh_asset.hpp"
#include "engine/core/xxhash64.hpp"

namespace engine::renderer::detail {

namespace {

// FNV-1a over the bytes of `v`.
template <typename T>
void hash_bytes(std::uint64_t& h, const T& v) {
    const auto bytes = std::as_bytes(std::span(&v, 1));
    for (const std::byte b : bytes) {
        h ^= static_cast<std::uint64_t>(b);
        h *= 1099511628211ULL;
    }
}

constexpr std::uint64_t k_fnv_basis = 14695981039346656037ULL;

// World-space bounds of `b` under `model`.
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

} // namespace

Footprint footprint(const InstancedDraw& d, const InstancedDrawList& list) {
    Footprint f;
    std::uint64_t key = k_fnv_basis;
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

SceneRecord batch_record(const Footprint& f, const VoxelVolume& volume) {
    SceneRecord r;
    r.key = f.key;
    r.hash = f.hash;
    r.always_dirty = f.skinned;
    // One voxel of margin: conservative voxelisation reaches into it.
    r.box = f.lo.x <= f.hi.x ? voxel_box_of(volume, f.lo, f.hi, 1) : VoxelBox{};
    return r;
}

SceneRecord tile_record(const TerrainHeightTile& t, const VoxelVolume& volume) {
    SceneRecord r;
    std::uint64_t key = k_fnv_basis;
    hash_bytes(key, t.origin_xz);
    hash_bytes(key, t.size_m);
    r.key = key;
    std::uint64_t h = key;
    hash_bytes(h, t.view);
    hash_bytes(h, t.base_y);
    hash_bytes(h, t.min_height);
    hash_bytes(h, t.max_height);
    hash_bytes(h, t.resolution);
    r.hash = h;
    // The voxeliser marks one voxel below the surface (watertight slopes):
    // one voxel of margin.
    const glm::vec3 lo{t.origin_xz.x, t.base_y + t.min_height, t.origin_xz.y};
    const glm::vec3 hi{t.origin_xz.x + t.size_m, t.base_y + t.max_height, t.origin_xz.y + t.size_m};
    r.box = voxel_box_of(volume, lo, hi, 1);
    return r;
}

VoxelBox dirty_box(std::span<const SceneRecord> before, std::span<const SceneRecord> now) {
    struct Slots {
        std::vector<const SceneRecord*> records;
        std::size_t matched = 0;
    };
    std::unordered_map<std::uint64_t, Slots> old;
    for (const SceneRecord& r : before) old[r.key].records.push_back(&r);
    VoxelBox dirty;
    for (const SceneRecord& r : now) {
        const auto it = old.find(r.key);
        if (it == old.end() || it->second.matched >= it->second.records.size()) {
            dirty = box_union(dirty, r.box);
            continue;
        }
        const SceneRecord& was = *it->second.records[it->second.matched++];
        if (was.hash != r.hash || r.always_dirty) dirty = box_union(dirty, box_union(was.box, r.box));
    }
    // Records of the last voxelisation with no counterpart now: removed.
    for (const auto& [key, slots] : old) {
        for (std::size_t i = slots.matched; i < slots.records.size(); ++i) {
            dirty = box_union(dirty, slots.records[i]->box);
        }
    }
    return dirty;
}

} // namespace engine::renderer::detail
