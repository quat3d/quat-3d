#include "engine/renderer/gi_spacing_advice.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "engine/asset/mesh_asset.hpp"

namespace engine::renderer {

GiSpacingAdvice gi_spacing_advice(std::span<const DrawItem> items, const glm::vec3& camera,
                                  float probe_spacing_m) {
    GiSpacingAdvice out;
    if (!(probe_spacing_m > 0.0F)) return out;
    float floor_y = -1e30F;
    float ceiling_y = 1e30F;
    for (const DrawItem& item : items) {
        if (item.mesh == nullptr || item.skinned_vertices != VK_NULL_HANDLE) continue;
        const asset::Aabb b = item.bounds.value_or(item.mesh->bounds);
        glm::vec3 lo(1e30F);
        glm::vec3 hi(-1e30F);
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 corner((k & 1) != 0 ? b.max.x : b.min.x, (k & 2) != 0 ? b.max.y : b.min.y,
                                   (k & 4) != 0 ? b.max.z : b.min.z);
            const glm::vec3 p = glm::vec3(item.model * glm::vec4(corner, 1.0F));
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const bool covers = camera.x >= lo.x && camera.x <= hi.x && camera.z >= lo.z &&
                            camera.z <= hi.z;
        const bool wide = hi.x - lo.x >= probe_spacing_m && hi.z - lo.z >= probe_spacing_m;
        if (!covers || !wide) continue;
        if (hi.y <= camera.y) floor_y = std::max(floor_y, hi.y);
        if (lo.y >= camera.y) ceiling_y = std::min(ceiling_y, lo.y);
    }
    if (floor_y < -1e29F || ceiling_y > 1e29F) return out;
    out.measured = true;
    out.free_height_m = ceiling_y - floor_y;
    out.rows = out.free_height_m / probe_spacing_m;
    out.too_coarse = out.rows < k_gi_min_probe_rows;
    return out;
}

std::optional<std::string> GiSpacingMonitor::check(std::span<const DrawItem> items,
                                                   const glm::vec3& camera, float probe_spacing_m) {
    const bool changed = probe_spacing_m != measured_spacing_ || items.size() != measured_draws_;
    if (!changed && ++since_measured_ < k_recheck_frames) return std::nullopt;
    measured_spacing_ = probe_spacing_m;
    measured_draws_ = items.size();
    since_measured_ = 0;
    if (probe_spacing_m == warned_spacing_) return std::nullopt;
    const GiSpacingAdvice advice = gi_spacing_advice(items, camera, probe_spacing_m);
    if (!advice.too_coarse) return std::nullopt;
    warned_spacing_ = probe_spacing_m;
    return std::format(
        "gi: probe_spacing_m {:.2f} m leaves {:.1f} probe rows across the {:.1f} m of free height at "
        "the camera, fewer than {:.0f}: the cache reads too bright between probes (#442). Set "
        "gi.probe_spacing_m to {:.2f} m or less (assets/scenes/gi_room.json uses 0.75 m)",
        probe_spacing_m, advice.rows, advice.free_height_m, k_gi_min_probe_rows,
        advice.free_height_m / k_gi_min_probe_rows);
}

} // namespace engine::renderer
