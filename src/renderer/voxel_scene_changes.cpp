#include "voxel_scene_changes.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_map>
#include <utility>

#include "engine/asset/material_asset.hpp"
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

void grow(WorldBox& box, const WorldBox& by) {
    box.lo = glm::min(box.lo, by.lo);
    box.hi = glm::max(box.hi, by.hi);
}

[[nodiscard]] std::uint64_t draw_key(const InstancedDraw& d) {
    // The assets' generations, not their addresses: a mesh or material
    // re-created at a reused address is a different draw (#501).
    std::uint64_t key = k_fnv_basis;
    hash_bytes(key, d.mesh != nullptr ? d.mesh->generation : std::uint64_t{0});
    hash_bytes(key, d.material != nullptr ? d.material->generation : std::uint64_t{0});
    hash_bytes(key, d.skinned_vertices);
    return key;
}

[[nodiscard]] std::span<const InstanceData> instances_of(const InstancedDraw& d,
                                                         const InstancedDrawList& list) {
    const std::size_t first = std::min<std::size_t>(d.first_instance, list.instances.size());
    const std::size_t count = std::min<std::size_t>(d.instance_count, list.instances.size() - first);
    return {list.instances.data() + first, count};
}

[[nodiscard]] std::uint64_t tile_key(const TerrainHeightTile& t) {
    std::uint64_t key = k_fnv_basis;
    hash_bytes(key, t.origin_xz);
    hash_bytes(key, t.size_m);
    return key;
}

[[nodiscard]] TileRecord tile_record(const TerrainHeightTile& t) {
    TileRecord r;
    r.key = tile_key(t);
    std::uint64_t h = r.key;
    // The revision tells a re-baked tile whose new image view reuses the old
    // handle value from an unchanged one (#501).
    hash_bytes(h, t.view);
    hash_bytes(h, t.revision);
    hash_bytes(h, t.base_y);
    hash_bytes(h, t.min_height);
    hash_bytes(h, t.max_height);
    hash_bytes(h, t.resolution);
    r.hash = h;
    r.box.lo = {t.origin_xz.x, t.base_y + t.min_height, t.origin_xz.y};
    r.box.hi = {t.origin_xz.x + t.size_m, t.base_y + t.max_height, t.origin_xz.y + t.size_m};
    return r;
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

// How far the in-order diff looks ahead for a run of placements that left
// or entered, and how many mismatches it tolerates before it falls back to
// the multiset diff (a reordered list).
constexpr std::size_t k_lookahead = 64;
[[nodiscard]] std::size_t mismatch_limit(std::size_t n) { return std::max<std::size_t>(16, n / 32); }

// Fills `r` (instances in list order, bounds) for this frame's `instances`
// of draw `d` and appends to `changed` the boxes of the instances that are
// not last frame's (`old`, null: a new draw): those that moved, entered or
// left. A world box (eight transformed corners) is computed only for a new
// instance; one that matches keeps its old box.
//
// Gathering keeps the placements' order, so a scroll that culls some in or
// out at the volume's edge leaves the rest in order: an in-order merge with
// a bounded lookahead (a run that left: the old list skips ahead; a run that
// entered: the new one does; neither: a moved instance) matches them in
// linear time. Equal instances are interchangeable, so when the list was
// reordered (too many mismatches) the multiset difference of the two lists
// sorted by hash decides instead; the in-order merge may report more
// boxes than that, never fewer.
void diff_instances(const InstancedDraw& d, std::span<const InstanceData> instances,
                    std::uint64_t key, const std::vector<InstanceRecord>* old, DrawRecord& r,
                    std::vector<WorldBox>& changed) {
    const std::size_t n = instances.size();
    std::vector<std::uint64_t> h(n);
    for (std::size_t k = 0; k < n; ++k) {
        h[k] = core::xxhash64(std::as_bytes(instances.subspan(k, 1)), key);
    }
    const auto box_of = [&](std::size_t k) {
        WorldBox b;
        if (d.mesh != nullptr) grow_bounds(b.lo, b.hi, d.mesh->bounds, instances[k].model);
        return b;
    };
    const std::vector<InstanceRecord> none;
    const std::vector<InstanceRecord>& a = old != nullptr ? *old : none;
    const std::size_t first_changed = changed.size();
    r.instances.clear();
    r.instances.reserve(n);
    std::size_t i = 0;
    std::size_t j = 0;
    std::size_t mismatches = 0;
    const std::size_t limit = old != nullptr ? mismatch_limit(n) : n + 1;
    while (j < n && mismatches <= limit) {
        if (i < a.size() && a[i].hash == h[j]) {
            r.instances.push_back({h[j], a[i].box});
            ++i;
            ++j;
            continue;
        }
        std::size_t left = 0;
        std::size_t entered = 0;
        for (std::size_t k = 1; k <= k_lookahead && left == 0 && entered == 0; ++k) {
            if (i + k < a.size() && a[i + k].hash == h[j]) left = k;
            if (i < a.size() && j + k < n && h[j + k] == a[i].hash) entered = k;
        }
        if (left != 0 && (entered == 0 || left <= entered)) {
            for (std::size_t e = 0; e < left; ++e) changed.push_back(a[i + e].box);
            i += left;
            mismatches += left;
        } else {
            const std::size_t run = entered != 0 ? entered : 1;
            if (entered == 0 && i < a.size()) changed.push_back(a[i++].box); // it moved
            for (std::size_t e = 0; e < run; ++e, ++j) {
                const WorldBox b = box_of(j);
                r.instances.push_back({h[j], b});
                changed.push_back(b);
            }
            mismatches += run;
        }
    }
    if (mismatches <= limit) {
        while (i < a.size()) changed.push_back(a[i++].box);
    } else {
        // Reordered: the multiset difference of the lists sorted by hash.
        changed.resize(first_changed);
        r.instances.clear();
        std::vector<std::pair<std::uint64_t, std::uint32_t>> now_sorted;
        now_sorted.reserve(n);
        for (std::size_t k = 0; k < n; ++k) now_sorted.emplace_back(h[k], static_cast<std::uint32_t>(k));
        std::ranges::sort(now_sorted);
        std::vector<std::pair<std::uint64_t, std::uint32_t>> old_sorted;
        old_sorted.reserve(a.size());
        for (std::size_t k = 0; k < a.size(); ++k) {
            old_sorted.emplace_back(a[k].hash, static_cast<std::uint32_t>(k));
        }
        std::ranges::sort(old_sorted);
        std::vector<WorldBox> boxes(n);
        std::size_t p = 0;
        for (const auto& [hash_k, k] : now_sorted) {
            while (p < old_sorted.size() && old_sorted[p].first < hash_k) {
                changed.push_back(a[old_sorted[p++].second].box);
            }
            if (p < old_sorted.size() && old_sorted[p].first == hash_k) {
                boxes[k] = a[old_sorted[p++].second].box;
            } else {
                boxes[k] = box_of(k);
                changed.push_back(boxes[k]);
            }
        }
        while (p < old_sorted.size()) changed.push_back(a[old_sorted[p++].second].box);
        for (std::size_t k = 0; k < n; ++k) r.instances.push_back({h[k], boxes[k]});
    }
    for (const InstanceRecord& ir : r.instances) grow(r.bounds, ir.box);
}

} // namespace

std::span<const WorldBox> SceneChanges::update(const InstancedDrawList* draws,
                                               std::span<const TerrainHeightTile> tiles) {
    changed_.clear();
    instances_diffed_ = 0;
    // Last frame's draws by key, in draw order: the n-th draw of a key now
    // is matched with the n-th then (InstancedMesh buckets split by LOD
    // bias, an entity draw beside an InstancedMesh of the same mesh). Draws
    // are few (one per mesh and material): a map is cheap here.
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> old_by_key;
    for (std::size_t i = 0; i < draws_.size(); ++i) old_by_key[draws_[i].key].push_back(i);
    std::unordered_map<std::uint64_t, std::size_t> seen;
    std::vector<bool> old_used(draws_.size(), false);
    std::vector<DrawRecord> now;
    if (draws != nullptr) {
        now.reserve(draws->draws.size());
        for (const InstancedDraw& d : draws->draws) {
            const std::uint64_t key = draw_key(d);
            const std::span<const InstanceData> instances = instances_of(d, *draws);
            const std::uint64_t hash = core::xxhash64(std::as_bytes(instances), key);
            const bool skinned = d.skinned_vertices != VK_NULL_HANDLE;
            DrawRecord* was = nullptr;
            if (const auto it = old_by_key.find(key); it != old_by_key.end()) {
                const std::size_t n = seen[key]++;
                if (n < it->second.size()) {
                    old_used[it->second[n]] = true;
                    was = &draws_[it->second[n]];
                }
            }
            // The early out: the same instance records as last frame.
            if (was != nullptr && !skinned && was->hash == hash) {
                now.push_back(std::move(*was));
                continue;
            }
            DrawRecord r;
            r.key = key;
            r.hash = hash;
            r.skinned = skinned;
            if (skinned) {
                if (d.mesh != nullptr) {
                    for (const InstanceData& inst : instances) {
                        grow_bounds(r.bounds.lo, r.bounds.hi, d.mesh->bounds, inst.model);
                    }
                }
                if (!r.bounds.empty()) {
                    const glm::vec3 g = (r.bounds.hi - r.bounds.lo) * k_skinned_bounds_growth;
                    r.bounds.lo -= g;
                    r.bounds.hi += g;
                    changed_.push_back(r.bounds);
                }
                if (was != nullptr) changed_.push_back(was->bounds);
                now.push_back(std::move(r));
                continue;
            }
            instances_diffed_ += instances.size();
            diff_instances(d, instances, key, was != nullptr ? &was->instances : nullptr, r,
                           changed_);
            now.push_back(std::move(r));
        }
    }
    // Draws of the last frame with no counterpart now: removed.
    for (std::size_t i = 0; i < draws_.size(); ++i) {
        if (old_used[i]) continue;
        if (draws_[i].skinned) {
            changed_.push_back(draws_[i].bounds);
            continue;
        }
        for (const InstanceRecord& ir : draws_[i].instances) changed_.push_back(ir.box);
    }
    draws_ = std::move(now);

    // Terrain tiles (a handful): matched by placement.
    std::vector<TileRecord> tiles_now;
    for (const TerrainHeightTile& t : tiles) {
        if (t.view == VK_NULL_HANDLE || !(t.size_m > 0.0F) || t.resolution == 0) continue;
        tiles_now.push_back(tile_record(t));
    }
    std::vector<bool> tile_used(tiles_.size(), false);
    for (const TileRecord& t : tiles_now) {
        bool kept = false;
        for (std::size_t i = 0; i < tiles_.size(); ++i) {
            if (tile_used[i] || tiles_[i].key != t.key) continue;
            tile_used[i] = true;
            kept = tiles_[i].hash == t.hash;
            if (!kept) changed_.push_back(tiles_[i].box);
            break;
        }
        if (!kept) changed_.push_back(t.box);
    }
    for (std::size_t i = 0; i < tiles_.size(); ++i) {
        if (!tile_used[i]) changed_.push_back(tiles_[i].box);
    }
    tiles_ = std::move(tiles_now);
    return changed_;
}

VoxelBox world_voxel_box(const VoxelVolume& volume, const WorldBox& box) {
    return box.empty() ? VoxelBox{} : voxel_box_of(volume, box.lo, box.hi, 1);
}

VoxelBox dirty_box(std::span<const WorldBox> changed, const VoxelVolume& volume,
                   std::span<const VoxelBox> covered) {
    VoxelBox dirty;
    for (const WorldBox& w : changed) {
        // voxel_box_of clips to the volume (empty where the box misses it).
        const VoxelBox b = world_voxel_box(volume, w);
        if (b.empty()) continue;
        std::int64_t inside = 0;
        for (const VoxelBox& c : covered) inside += box_volume(intersect(b, c));
        if (inside >= box_volume(b)) continue; // the covering boxes are disjoint
        dirty = box_union(dirty, b);
    }
    return dirty;
}

} // namespace engine::renderer::detail
