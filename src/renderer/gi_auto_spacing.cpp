#include "engine/renderer/gi_auto_spacing.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/asset/mesh_asset.hpp"

namespace engine::renderer {

namespace {

constexpr int   k_column_radius = 2;       // columns either side of the camera
constexpr float k_column_step_m = 1.0F;    // apart
constexpr float k_min_box_width_m = 1.0F;  // a floor or ceiling is at least this across
constexpr float k_min_measured_share = 0.4F;
constexpr float k_finer_margin = 0.9F;     // finer once the height needs it by a tenth
constexpr float k_coarser_margin = 1.15F;  // coarser once it allows it by 15 %

struct WorldBox {
    glm::vec3 lo;
    glm::vec3 hi;
};

// The static draws' world boxes at least k_min_box_width_m across in x and z
// that reach the neighbourhood around `camera`.
std::vector<WorldBox> wide_boxes(std::span<const DrawItem> items, const glm::vec3& camera) {
    const float reach = static_cast<float>(k_column_radius) * k_column_step_m;
    std::vector<WorldBox> out;
    for (const DrawItem& item : items) {
        if (item.mesh == nullptr || item.skinned_vertices != VK_NULL_HANDLE) continue;
        const asset::Aabb b = item.bounds.value_or(item.mesh->bounds);
        WorldBox w{glm::vec3(1e30F), glm::vec3(-1e30F)};
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 corner((k & 1) != 0 ? b.max.x : b.min.x, (k & 2) != 0 ? b.max.y : b.min.y,
                                   (k & 4) != 0 ? b.max.z : b.min.z);
            const glm::vec3 p = glm::vec3(item.model * glm::vec4(corner, 1.0F));
            w.lo = glm::min(w.lo, p);
            w.hi = glm::max(w.hi, p);
        }
        if (w.hi.x - w.lo.x < k_min_box_width_m || w.hi.z - w.lo.z < k_min_box_width_m) continue;
        if (w.hi.x < camera.x - reach || w.lo.x > camera.x + reach || w.hi.z < camera.z - reach ||
            w.lo.z > camera.z + reach) {
            continue;
        }
        out.push_back(w);
    }
    return out;
}

} // namespace

GiFreeHeight measure_gi_free_height(std::span<const DrawItem> items, const glm::vec3& camera) {
    GiFreeHeight out;
    const std::vector<WorldBox> boxes = wide_boxes(items, camera);
    const int side = 2 * k_column_radius + 1;
    std::vector<float> heights;
    for (int iz = -k_column_radius; iz <= k_column_radius; ++iz) {
        for (int ix = -k_column_radius; ix <= k_column_radius; ++ix) {
            const float x = camera.x + static_cast<float>(ix) * k_column_step_m;
            const float z = camera.z + static_cast<float>(iz) * k_column_step_m;
            float floor_y = -1e30F;
            float ceiling_y = 1e30F;
            for (const WorldBox& b : boxes) {
                if (x < b.lo.x || x > b.hi.x || z < b.lo.z || z > b.hi.z) continue;
                if (b.hi.y <= camera.y) floor_y = std::max(floor_y, b.hi.y);
                if (b.lo.y >= camera.y) ceiling_y = std::min(ceiling_y, b.lo.y);
            }
            if (floor_y < -1e29F || ceiling_y > 1e29F) continue;
            heights.push_back(ceiling_y - floor_y);
        }
    }
    out.columns = static_cast<int>(heights.size());
    if (static_cast<float>(heights.size()) < k_min_measured_share * static_cast<float>(side * side)) {
        return out;
    }
    std::sort(heights.begin(), heights.end());
    out.measured = true;
    out.height_m = heights[heights.size() / 2];
    return out;
}

int pick_gi_spacing_rung(float free_height_m, int current) {
    const int last = static_cast<int>(k_gi_spacing_ladder.size()) - 1;
    const float target = free_height_m / k_gi_auto_rows;
    int raw = 0;
    for (int r = 0; r <= last; ++r) {
        if (k_gi_spacing_ladder[static_cast<std::size_t>(r)] <= target) raw = r;
    }
    if (current < 0 || current > last || raw == current) return raw;
    const float held = k_gi_spacing_ladder[static_cast<std::size_t>(current)];
    if (raw < current) {
        // Needs a finer rung: only once the target is clearly below the held one.
        return target < held * k_finer_margin ? raw : current;
    }
    // Allows a coarser one: the coarsest rung the height allows with a margin
    // (none, if it does not clear one past the held rung).
    int up = current;
    for (int r = current + 1; r <= last; ++r) {
        if (k_gi_spacing_ladder[static_cast<std::size_t>(r)] * k_coarser_margin <= target) up = r;
    }
    return up;
}

GiSettings gi_settings_with_spacing(const GiSettings& settings, float spacing_m) {
    GiSettings s = settings;
    s.probe_spacing_m = spacing_m;
    // A quality preset fixes the counts (sanitized() would restore them): a
    // finer spacing then covers a smaller volume instead of costing more.
    if (spacing_m < GiSettings::k_default_spacing_m && s.quality == static_cast<int>(GiQuality::custom)) {
        const int wanted = static_cast<int>(std::ceil(k_gi_auto_extent_m / spacing_m));
        s.probes_xz = std::min(std::max(s.probes_xz, wanted), GiSettings::k_probes_xz.max);
        const int tall = static_cast<int>(std::ceil(k_gi_auto_height_m / spacing_m));
        s.probes_y = std::min(std::max(s.probes_y, tall), GiSettings::k_probes_y.max);
    }
    return s;
}

GiCost gi_cost(const GiSettings& settings) {
    const GiSettings s = settings.sanitized();
    GiCost c;
    c.probes_per_cascade = static_cast<std::uint64_t>(s.probes_xz) * static_cast<std::uint64_t>(s.probes_y) *
                           static_cast<std::uint64_t>(s.probes_xz);
    c.rays_per_frame = c.probes_per_cascade * static_cast<std::uint64_t>(s.cascades) *
                       static_cast<std::uint64_t>(s.rays_per_probe) /
                       static_cast<std::uint64_t>(s.update_period);
    return c;
}

namespace {

// The finest rung at or coarser than `rung` whose lattice fits the probe budget.
int rung_within_budget(const GiSettings& settings, int rung) {
    const int last = static_cast<int>(k_gi_spacing_ladder.size()) - 1;
    while (rung < last &&
           gi_cost(gi_settings_with_spacing(settings, k_gi_spacing_ladder[static_cast<std::size_t>(rung)]))
                   .probes_per_cascade > k_gi_auto_max_probes) {
        ++rung;
    }
    return rung;
}

} // namespace

GiSettings GiAutoSpacing::resolve(const GiSettings& settings, std::span<const DrawItem> items,
                                  const glm::vec3& camera, bool reproducible) {
    status_.automatic = settings.auto_spacing();
    if (!status_.automatic) {
        status_.frozen = false;
        status_.spacing_m = settings.spacing_m();
        status_.wanted_spacing_m = status_.spacing_m;
        status_.limited = false;
        status_.rung = -1;
        // Start over if it goes back to auto.
        measured_draws_ = static_cast<std::size_t>(-1);
        candidate_ = -1;
        candidate_count_ = 0;
        last_wanted_ = -1;
        stable_ = 0;
        settled_ = 0;
        return settings;
    }
    if (status_.frozen) return gi_settings_with_spacing(settings, status_.spacing_m);
    // Nothing to measure yet (the scene is still loading): the default.
    if (items.empty()) {
        status_.spacing_m = GiSettings::k_default_spacing_m;
        status_.wanted_spacing_m = status_.spacing_m;
        status_.limited = false;
        return gi_settings_with_spacing(settings, status_.spacing_m);
    }
    const bool changed = items.size() != measured_draws_;
    if (changed || ++since_measured_ >= k_measure_frames) {
        measured_draws_ = items.size();
        since_measured_ = 0;
        const GiFreeHeight h = measure_gi_free_height(items, camera);
        status_.measured = h.measured;
        status_.free_height_m = h.height_m;
        const int last = static_cast<int>(k_gi_spacing_ladder.size()) - 1;
        const int wanted = h.measured ? pick_gi_spacing_rung(h.height_m, status_.rung) : last;
        if (status_.rung < 0 || reproducible) {
            status_.rung = wanted; // the first choice; a reproducible run follows it until it freezes
            candidate_ = -1;
            candidate_count_ = 0;
        } else if (wanted == status_.rung) {
            candidate_ = -1;
            candidate_count_ = 0;
        } else {
            candidate_count_ = wanted == candidate_ ? candidate_count_ + 1 : 1;
            candidate_ = wanted;
            if (candidate_count_ >= k_debounce) {
                status_.rung = wanted;
                candidate_ = -1;
                candidate_count_ = 0;
            }
        }
        if (reproducible) {
            // Freeze on a loaded scene: a valid measurement that two periods
            // in a row agreed on (with the draw count unchanged), or open air
            // that stayed unchanged for several periods.
            settled_ = changed ? 0 : settled_ + 1;
            stable_ = (!changed && h.measured && wanted == last_wanted_) ? stable_ + 1 : 0;
            if (stable_ >= 1 || (!h.measured && settled_ >= k_unmeasured_settle)) status_.frozen = true;
        }
        last_wanted_ = h.measured ? wanted : -1;
    }
    const int effective = rung_within_budget(settings, status_.rung);
    status_.limited = effective != status_.rung;
    status_.wanted_spacing_m = k_gi_spacing_ladder[static_cast<std::size_t>(status_.rung)];
    status_.spacing_m = k_gi_spacing_ladder[static_cast<std::size_t>(effective)];
    return gi_settings_with_spacing(settings, status_.spacing_m);
}

} // namespace engine::renderer
