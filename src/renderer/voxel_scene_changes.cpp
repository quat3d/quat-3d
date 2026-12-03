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
    f.instances.reserve(instances.size());
    for (const InstanceData& inst : instances) {
        InstanceFootprint i;
        // Thousands of placements a frame: xxhash64 over each record.
        i.hash = core::xxhash64(std::as_bytes(std::span(&inst, 1)), key);
        if (d.mesh != nullptr) grow_bounds(i.lo, i.hi, d.mesh->bounds, inst.model);
        f.lo = glm::min(f.lo, i.lo);
        f.hi = glm::max(f.hi, i.hi);
        f.instances.push_back(i);
    }
    f.skinned = d.skinned_vertices != VK_NULL_HANDLE;
    if (f.skinned && f.lo.x <= f.hi.x) {
        const glm::vec3 grow = (f.hi - f.lo) * k_skinned_bounds_growth;
        f.lo -= grow;
        f.hi += grow;
    }
    return f;
}

namespace {

// One voxel of margin: conservative voxelisation reaches into it.
[[nodiscard]] VoxelBox bounds_box(const VoxelVolume& volume, const glm::vec3& lo,
                                  const glm::vec3& hi) {
    return lo.x <= hi.x ? voxel_box_of(volume, lo, hi, 1) : VoxelBox{};
}

[[nodiscard]] std::int64_t box_volume(const VoxelBox& b) {
    if (b.empty()) return 0;
    const glm::i64vec3 e = glm::i64vec3(b.hi - b.lo) + std::int64_t{1};
    return e.x * e.y * e.z;
}

[[nodiscard]] VoxelBox intersect(const VoxelBox& a, const VoxelBox& b) {
    const VoxelBox r{glm::max(a.lo, b.lo), glm::min(a.hi, b.hi)};
    return r.empty() ? VoxelBox{} : r;
}

} // namespace

void append_records(const Footprint& f, const VoxelVolume& volume, std::vector<SceneRecord>& out) {
    if (f.skinned) {
        out.push_back({f.key, 0, true, bounds_box(volume, f.lo, f.hi)});
        return;
    }
    for (const InstanceFootprint& i : f.instances) {
        out.push_back({f.key, i.hash, false, bounds_box(volume, i.lo, i.hi)});
    }
}

VoxelBox batch_box(const Footprint& f, const VoxelVolume& volume) {
    return bounds_box(volume, f.lo, f.hi);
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

VoxelBox dirty_box(std::span<const SceneRecord> before, std::span<const SceneRecord> now,
                   const VoxelVolume& volume, std::span<const VoxelBox> covered) {
    struct Identity {
        std::uint64_t key = 0;
        std::uint64_t hash = 0;
        bool operator==(const Identity&) const = default;
    };
    struct IdentityHash {
        std::size_t operator()(const Identity& i) const {
            return static_cast<std::size_t>(i.key ^ (i.hash * 0x9E3779B97F4A7C15ULL));
        }
    };
    struct Slots {
        std::vector<const SceneRecord*> records;
        std::size_t matched = 0;
    };
    const VoxelBox whole{volume.base, volume.base + volume.dims - 1};
    VoxelBox dirty;
    const auto add = [&](const VoxelBox& box) {
        const VoxelBox b = intersect(box, whole);
        if (b.empty()) return;
        std::int64_t inside = 0;
        for (const VoxelBox& c : covered) inside += box_volume(intersect(b, c));
        if (inside >= box_volume(b)) return; // the covering boxes are disjoint
        dirty = box_union(dirty, b);
    };
    std::unordered_map<Identity, Slots, IdentityHash> old;
    for (const SceneRecord& r : before) old[{r.key, r.hash}].records.push_back(&r);
    for (const SceneRecord& r : now) {
        const auto it = old.find({r.key, r.hash});
        if (it == old.end() || it->second.matched >= it->second.records.size()) {
            add(r.box);
            continue;
        }
        const SceneRecord& was = *it->second.records[it->second.matched++];
        if (r.always_dirty) {
            add(was.box);
            add(r.box);
        }
    }
    // Records of the last voxelisation with no counterpart now: removed.
    for (const auto& [identity, slots] : old) {
        for (std::size_t i = slots.matched; i < slots.records.size(); ++i) add(slots.records[i]->box);
    }
    return dirty;
}

} // namespace engine::renderer::detail
