#include "engine/renderer/voxel_regions.hpp"

#include <algorithm>

#include <glm/gtc/matrix_transform.hpp>

namespace engine::renderer {

namespace {

[[nodiscard]] int euclid_mod(int a, int n) {
    const int m = a % n;
    return m < 0 ? m + n : m;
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
