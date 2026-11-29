// Scatter brush strokes (ROADMAP R9.5): seeded add / erase dabs applied in
// order to a layer of world-space placements. Replaying the same stroke list
// gives the same bits, so undo is popping a stroke and regenerating. See
// include/engine/scene/scatter_domains.hpp.
//
// An add dab throws up to 8 darts per wanted placement, uniform in the disc
// (rejection from the bounding square: no trigonometry), and keeps a dart
// that is at least min_spacing (XZ) from every placement already in the
// layer and from the dab's earlier darts: dart throwing, the classic
// Poisson-disc construction (Cook, "Stochastic Sampling in Computer
// Graphics", ACM TOG 5(1), 1986), so painting over a spot again fills gaps
// instead of piling up. An erase dab removes each placement inside it with
// probability `strength`, decided by a hash of (seed, the placement's
// position bits), so it does not depend on the list order.
//
// Deterministic across platforms: + - * / sqrt only, no contraction.

#include <algorithm>
#include <cmath>

#include "scatter_random.hpp"

namespace engine::scene {

using namespace scatter_detail;

void apply_stroke(std::vector<ScatterPlacement>& placements, const ScatterStroke& stroke, const ScatterStyle& style,
                  float min_spacing, const glm::vec3& origin, const ScatterGround& ground,
                  const ScatterMaskSet& masks, std::size_t limit) {
    if (!std::isfinite(stroke.radius) || !(stroke.radius > 0.0F) || !std::isfinite(stroke.centre.x) ||
        !std::isfinite(stroke.centre.y)) {
        return;
    }
    const float r = std::min(stroke.radius, k_scatter_max_stroke_radius);
    const float r2 = r * r;
    const glm::vec2 c(origin.x + stroke.centre.x, origin.z + stroke.centre.y);
    const std::uint64_t stream = mix(mix(static_cast<std::uint64_t>(stroke.seed), k_stream_brush),
                                     static_cast<std::uint64_t>(stroke.op));

    if (stroke.op == ScatterStrokeOp::erase) {
        const float strength = std::isfinite(stroke.strength) ? std::clamp(stroke.strength, 0.0F, 1.0F) : 0.0F;
        std::erase_if(placements, [&](const ScatterPlacement& p) {
            const float dx = p.position.x - c.x;
            const float dz = p.position.z - c.y;
            if (dx * dx + dz * dz > r2) return false;
            if (strength >= 1.0F) return true;
            const std::uint64_t key = mix(mix(stream, float_bits(p.position.x)), float_bits(p.position.z));
            return unit_from_bits(splitmix64(key)) < strength;
        });
        return;
    }

    if (placements.size() >= limit || !std::isfinite(stroke.density) || !(stroke.density > 0.0F)) return;
    constexpr float pi = 3.14159265358979324F;
    const float wanted = std::round(std::min(stroke.density, 100.0F) * (pi * r2));
    const auto target = static_cast<std::size_t>(
        std::min(static_cast<double>(wanted), static_cast<double>(limit - placements.size())));
    if (target == 0) return;

    const float spacing = std::isfinite(min_spacing) ? std::max(min_spacing, 0.0F) : 0.0F;
    SpacingGrid grid(spacing, false);
    if (grid.active()) {
        const float reach = r + spacing;
        for (const ScatterPlacement& p : placements) {
            const float dx = p.position.x - c.x;
            const float dz = p.position.z - c.y;
            if (dx * dx + dz * dz <= reach * reach) grid.insert(p.position);
        }
    }
    const std::size_t attempts = std::min<std::size_t>(target * 8, 1U << 20);
    std::size_t added = 0;
    for (std::size_t k = 0; k < attempts && added < target; ++k) {
        const std::uint64_t key = mix(stream, k);
        const std::uint64_t h0 = splitmix64(key ^ 0xB2U);
        const std::uint64_t h1 = splitmix64(h0);
        const float x = (unit_from_bits(h0) * 2.0F - 1.0F) * r;
        const float z = (unit_from_bits(h1) * 2.0F - 1.0F) * r;
        if (x * x + z * z > r2) continue;
        glm::vec3 at(c.x + x, origin.y, c.y + z);
        if (!grid.fits(at)) continue;
        GroundSample g{origin.y, glm::vec3(0.0F, 1.0F, 0.0F)};
        if (ground.sample) {
            const std::optional<GroundSample> hit = ground.sample(at.x, at.z);
            if (!hit) continue;
            g = *hit;
        }
        if (!ground_ok(style, g)) continue;
        at.y = g.height;
        if (!masks.empty() && !masks_accept(masks, at, ground)) continue;
        const PlacementDraws dr = draws(key);
        const glm::quat base = style.random_yaw ? yaw_quat(dr.yaw) : glm::quat(1.0F, 0.0F, 0.0F, 0.0F);
        grid.insert(at);
        placements.push_back(place(style, at, g.normal, base, dr));
        ++added;
    }
}

} // namespace engine::scene
