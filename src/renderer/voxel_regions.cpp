#include "engine/renderer/voxel_regions.hpp"

#include <algorithm>

#include <glm/gtc/matrix_transform.hpp>

namespace engine::renderer {

namespace {

[[nodiscard]] int euclid_mod(int a, int n) {
    const int m = a % n;
    return m < 0 ? m + n : m;
}

[[nodiscard]] std::int64_t box_voxels(const VoxelBox& b) {
    if (b.empty()) return 0;
    const glm::ivec3 n = b.hi - b.lo + 1;
    return static_cast<std::int64_t>(n.x) * n.y * n.z;
}

[[nodiscard]] VoxelBox clip_to(const VoxelBox& b, const VoxelBox& bounds) {
    const VoxelBox r{glm::max(b.lo, bounds.lo), glm::min(b.hi, bounds.hi)};
    return r.empty() || b.empty() ? VoxelBox{} : r;
}

// The parts of `box` that lie in none of `cuts`.
[[nodiscard]] std::vector<VoxelBox> without(const VoxelBox& box, std::span<const VoxelBox> cuts) {
    std::vector<VoxelBox> pieces;
    if (!box.empty()) pieces.push_back(box);
    for (const VoxelBox& cut : cuts) {
        std::vector<VoxelBox> next;
        for (const VoxelBox& p : pieces) {
            for (const VoxelBox& q : box_subtract(p, cut)) next.push_back(q);
        }
        pieces = std::move(next);
    }
    return pieces;
}

[[nodiscard]] bool contains(const VoxelRegion& r, const glm::ivec3& p) {
    return !r.empty() && glm::all(glm::lessThanEqual(r.lo, p)) &&
           glm::all(glm::lessThanEqual(p, r.hi));
}

} // namespace

VoxelBox box_union(const VoxelBox& a, const VoxelBox& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    return {glm::min(a.lo, b.lo), glm::max(a.hi, b.hi)};
}

VoxelBox voxel_box_of(const VoxelVolume& volume, const glm::vec3& lo, const glm::vec3& hi,
                      int margin) {
    if (!(volume.voxel_size > 0.0F)) return {};
    // Absolute voxels straight from world coordinates (the same box whatever
    // the volume's placement), clamped in float to just beyond the margin
    // around the volume, so a far box never overflows the int conversion
    // and one that misses the volume by more than the margin stays clear of
    // it (#491 review: clamping to one voxel beyond, then adding the
    // margin, put every far box on the volume's face).
    const glm::vec3 first = glm::vec3(volume.base - margin - 1);
    const glm::vec3 last = glm::vec3(volume.base + volume.dims + margin);
    const glm::vec3 a = glm::clamp(glm::floor(lo / volume.voxel_size), first, last);
    const glm::vec3 b = glm::clamp(glm::floor(hi / volume.voxel_size), first, last);
    VoxelBox box{glm::max(glm::ivec3(a) - margin, volume.base),
                 glm::min(glm::ivec3(b) + margin, volume.base + volume.dims - 1)};
    return box.empty() ? VoxelBox{} : box;
}

VoxelRegion region_in(const VoxelVolume& volume, const VoxelBox& box) {
    if (box.empty()) return {};
    VoxelRegion r{glm::max(box.lo - volume.base, glm::ivec3(0)),
                  glm::min(box.hi - volume.base, volume.dims - 1)};
    return r.empty() ? VoxelRegion{} : r;
}

VoxelBudgetSplit split_voxel_budget(const VoxelBox& pending, std::int64_t max_voxels) {
    if (pending.empty()) return {};
    const glm::ivec3 size = pending.hi - pending.lo + 1;
    const auto voxels = [](const glm::ivec3& v) {
        return static_cast<std::int64_t>(v.x) * v.y * v.z;
    };
    if (voxels(size) <= max_voxels) return {pending, {}};
    int axis = 0;
    for (int a = 1; a < 3; ++a) {
        if (size[a] > size[axis]) axis = a;
    }
    const std::int64_t area = voxels(size) / size[axis];
    const auto thick = static_cast<int>(
        std::clamp<std::int64_t>(max_voxels / std::max<std::int64_t>(area, 1), 1, size[axis]));
    VoxelBox now = pending;
    VoxelBox later = pending;
    now.hi[axis] = pending.lo[axis] + thick - 1;
    later.lo[axis] = pending.lo[axis] + thick;
    return {now, later};
}

std::vector<VoxelBox> box_subtract(const VoxelBox& box, const VoxelBox& cut) {
    if (box.empty()) return {};
    const VoxelBox inter{glm::max(box.lo, cut.lo), glm::min(box.hi, cut.hi)};
    if (cut.empty() || inter.empty()) return {box};
    std::vector<VoxelBox> out;
    VoxelBox rest = box; // shrinks to `inter`, which is dropped
    for (int a = 0; a < 3; ++a) {
        if (rest.lo[a] < inter.lo[a]) {
            VoxelBox piece = rest;
            piece.hi[a] = inter.lo[a] - 1;
            out.push_back(piece);
            rest.lo[a] = inter.lo[a];
        }
        if (rest.hi[a] > inter.hi[a]) {
            VoxelBox piece = rest;
            piece.lo[a] = inter.hi[a] + 1;
            out.push_back(piece);
            rest.hi[a] = inter.hi[a];
        }
    }
    return out;
}

std::vector<VoxelBox> voxel_pending_step(VoxelPending& pending, const VoxelBox& changed,
                                         std::span<const VoxelBox> covered, const VoxelBox& bounds,
                                         std::int64_t max_voxels, int max_boxes) {
    // What still waits, kept to the volume (a part that scrolled out comes
    // back in a slab) and minus the slabs this frame rebuilds anyway.
    std::vector<VoxelBox> kept;
    for (const VoxelBox& b : pending.boxes) {
        for (const VoxelBox& p : without(clip_to(b, bounds), covered)) kept.push_back(p);
    }
    // The new change queues behind it, minus what already waits.
    std::vector<VoxelBox> added;
    for (const VoxelBox& f : without(clip_to(changed, bounds), covered)) {
        for (const VoxelBox& p : without(f, kept)) added.push_back(p);
    }
    kept.insert(kept.end(), added.begin(), added.end());
    if (kept.size() > k_voxel_pending_max) {
        VoxelBox all = kept.front();
        for (const VoxelBox& b : kept) all = box_union(all, b);
        kept = without(all, covered);
    }
    // Oldest first, until the voxel or box allowance is used.
    std::vector<VoxelBox> now;
    std::int64_t left = max_voxels;
    const auto room = static_cast<std::size_t>(std::max(max_boxes, 1));
    while (!kept.empty() && now.size() < room && left > 0) {
        const VoxelBudgetSplit s = split_voxel_budget(kept.front(), left);
        now.push_back(s.now);
        left -= box_voxels(s.now);
        if (s.later.empty()) {
            kept.erase(kept.begin());
        } else {
            kept.front() = s.later;
            break;
        }
    }
    pending.boxes = std::move(kept);
    return now;
}

std::vector<VoxelRegion>
voxel_level_boxes(VoxelLevelState& state, const VoxelVolume& now, std::uint64_t signature,
                  const std::function<VoxelBox(std::span<const VoxelBox>)>& dirty_of,
                  std::int64_t budget) {
    std::vector<VoxelRegion> boxes;
    if (!state.voxelised || signature != state.signature) {
        state.pending.boxes.clear();
        boxes.push_back(full_region(now));
    } else {
        boxes = scroll_slabs(state.volume, now);
        // Changes inside the slabs are rebuilt with them.
        std::vector<VoxelBox> covered;
        for (const VoxelRegion& r : boxes) covered.push_back({r.lo + now.base, r.hi + now.base});
        const VoxelBox bounds{now.base, now.base + now.dims - 1};
        // The slabs take clip slots (at most k_voxel_clip_slots in all, or
        // clip_boxes falls back to the whole volume): the carry-over gets
        // the rest, one at least.
        const int slots = std::max(1, k_voxel_clip_slots - static_cast<int>(boxes.size()));
        for (const VoxelBox& b : voxel_pending_step(state.pending, dirty_of(covered), covered,
                                                    bounds, budget, slots)) {
            const VoxelRegion region = region_in(now, b);
            if (!region.empty()) boxes.push_back(region);
        }
    }
    state.volume = now;
    state.signature = signature;
    state.voxelised = true;
    return clip_boxes(std::move(boxes), now);
}

glm::ivec3 voxel_storage(const VoxelVolume& volume, const glm::ivec3& p) {
    const glm::ivec3 a = volume.base + p;
    return {euclid_mod(a.x, volume.dims.x), euclid_mod(a.y, volume.dims.y),
            euclid_mod(a.z, volume.dims.z)};
}

std::vector<VoxelRegion> scroll_slabs(const VoxelVolume& before, const VoxelVolume& now) {
    if (before.dims != now.dims || before.voxel_size != now.voxel_size) return {full_region(now)};
    const glm::ivec3 shift = now.base - before.base;
    if (glm::any(glm::greaterThanEqual(glm::abs(shift), now.dims))) return {full_region(now)};
    std::vector<VoxelRegion> out;
    // The range of `now`'s indices the old volume held, per axis.
    const glm::ivec3 kept_lo = glm::max(-shift, glm::ivec3(0));
    const glm::ivec3 kept_hi = glm::min(now.dims - 1 - shift, now.dims - 1);
    VoxelRegion rest = full_region(now); // the part not yet in a slab
    for (int a = 0; a < 3; ++a) {
        if (shift[a] == 0) continue;
        VoxelRegion slab = rest;
        if (shift[a] > 0) {
            slab.lo[a] = kept_hi[a] + 1;
            rest.hi[a] = kept_hi[a];
        } else {
            slab.hi[a] = kept_lo[a] - 1;
            rest.lo[a] = kept_lo[a];
        }
        out.push_back(slab);
    }
    return out;
}

std::vector<VoxelRegion> clip_boxes(std::vector<VoxelRegion> boxes, const VoxelVolume& volume) {
    std::erase_if(boxes, [](const VoxelRegion& r) { return r.empty(); });
    if (boxes.size() > static_cast<std::size_t>(k_voxel_clip_slots)) return {full_region(volume)};
    return boxes;
}

int voxel_clip_owner(std::span<const VoxelRegion> clips, const glm::ivec3& p) {
    for (std::size_t i = 0; i < clips.size(); ++i) {
        if (contains(clips[i], p)) return static_cast<int>(i);
    }
    return -1;
}

glm::mat4 voxel_gather_cull(const VoxelVolume& coarsest) {
    const float grow = static_cast<float>(k_voxel_gather_margin) * coarsest.voxel_size;
    const glm::vec3 lo = coarsest.min_corner() - grow;
    const glm::vec3 hi = coarsest.min_corner() + glm::vec3(coarsest.dims) * coarsest.voxel_size + grow;
    // Looking down -z with the identity view: view-space z in [-far, -near].
    return glm::ortho(lo.x, hi.x, lo.y, hi.y, -hi.z, -lo.z);
}

} // namespace engine::renderer
