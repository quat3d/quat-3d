// Scatter masks (ROADMAP R9.5): inclusion / exclusion by distance to curves,
// polygons, boxes and spheres, and by terrain paint. See
// include/engine/scene/scatter_domains.hpp.
//
// Deterministic across platforms (+ - * / sqrt only, no contraction): curve
// distances come from engine_spline's closest_point, polygons use the
// crossing-number test plus the squared distance to each edge.

#include <algorithm>
#include <cmath>
#include <optional>

#include "engine/spline/queries.hpp"
#include "scatter_random.hpp"

namespace engine::scene {

using namespace scatter_detail;

namespace {

// Squared distance from p to the segment [a, b] (XZ).
[[nodiscard]] float segment_distance2(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const glm::vec2 ap = p - a;
    const float len2 = glm::dot(ab, ab);
    float t = len2 > 0.0F ? glm::dot(ap, ab) / len2 : 0.0F;
    t = std::clamp(t, 0.0F, 1.0F);
    const glm::vec2 d = ap - ab * t;
    return glm::dot(d, d);
}

// Crossing-number point-in-polygon test (even-odd rule).
[[nodiscard]] bool inside_polygon(const std::vector<glm::vec2>& ring, const glm::vec2& p) {
    bool inside = false;
    const std::size_t n = ring.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const glm::vec2& a = ring[i];
        const glm::vec2& b = ring[j];
        if ((a.y > p.y) != (b.y > p.y)) {
            const float x = a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x);
            if (p.x < x) inside = !inside;
        }
    }
    return inside;
}

} // namespace

bool mask_contains(const ScatterMaskSet::Entry& entry, const glm::vec3& world, const ScatterGround& ground) {
    const ScatterMask& m = *entry.mask;
    const glm::vec2 xz(world.x, world.z);
    switch (m.kind) {
    case ScatterMaskKind::curve: {
        for (const spline::Curve& c : entry.curves) {
            const std::optional<spline::ClosestPoint> cp = spline::closest_point(c, world, true);
            if (!cp) continue;
            const float reach = m.distance + m.width_factor * (c.sample(cp->param).width * 0.5F);
            if (cp->gap <= reach) return true;
        }
        return false;
    }
    case ScatterMaskKind::polygon: {
        if (m.polygon.size() < 3) return false;
        if (inside_polygon(m.polygon, xz)) return true;
        const float d = std::max(m.distance, 0.0F);
        if (d <= 0.0F) return false;
        const float d2 = d * d;
        const std::size_t n = m.polygon.size();
        for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
            if (segment_distance2(xz, m.polygon[j], m.polygon[i]) <= d2) return true;
        }
        return false;
    }
    case ScatterMaskKind::box: {
        const glm::vec3 d = world - m.centre;
        const glm::vec2 sc = turn_sincos(m.yaw_deg * (1.0F / 360.0F));
        // Undo the box's yaw (a rotation about +Y by yaw maps local +X to
        // (cos, 0, -sin)).
        const float lx = sc.y * d.x - sc.x * d.z;
        const float lz = sc.x * d.x + sc.y * d.z;
        return std::abs(lx) <= m.half_extents.x && std::abs(d.y) <= m.half_extents.y &&
               std::abs(lz) <= m.half_extents.z;
    }
    case ScatterMaskKind::sphere: {
        const glm::vec3 d = world - m.centre;
        return glm::dot(d, d) <= m.radius * m.radius;
    }
    case ScatterMaskKind::paint: {
        float w = 0.0F;
        if (ground.paint) w = ground.paint(m.channel, world.x, world.z).value_or(0.0F);
        return w >= m.range.x && w <= m.range.y;
    }
    }
    return false;
}

bool masks_accept(const ScatterMaskSet& masks, const glm::vec3& world, const ScatterGround& ground) {
    bool any_include = false;
    bool included = false;
    for (const ScatterMaskSet::Entry& e : masks.entries) {
        if (e.mask->mode == ScatterMaskMode::include) {
            any_include = true;
            if (!included && mask_contains(e, world, ground)) included = true;
        } else if (mask_contains(e, world, ground)) {
            return false;
        }
    }
    return !any_include || included;
}

} // namespace engine::scene
