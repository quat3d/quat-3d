// Shared placement maths of the scatter domains (ROADMAP R9.5): the
// deterministic sine / cosine, orientations, ground limits and the minimum-
// spacing grid. See include/engine/scene/scatter_domains.hpp. Compiled
// without floating-point contraction (src/scene/CMakeLists.txt).

#include <algorithm>
#include <cmath>
#include <limits>

#include "scatter_random.hpp"

namespace engine::scene {

glm::vec2 turn_sincos(float turns) {
    if (!std::isfinite(turns)) return {0.0F, 1.0F};
    // Reduce to the nearest quarter turn q and a remainder x in [-pi/4, pi/4]
    // (both steps exact: r * 4 scales by a power of two, and subtracting the
    // nearby integer q is exact by Sterbenz's lemma for these magnitudes).
    const float r = turns - std::floor(turns); // [0, 1]
    const float r4 = r * 4.0F;
    const float qf = std::floor(r4 + 0.5F);
    const float f = r4 - qf; // [-0.5, 0.5]
    const auto q = static_cast<int>(qf) & 3;
    constexpr float half_pi = 1.57079632679489662F;
    const float x = f * half_pi;
    const float x2 = x * x;
    // Taylor series to x^11 / x^12 (the next terms are below 1e-12 for
    // |x| <= pi/4), in Horner form.
    float s = 1.0F / 39916800.0F;
    s = s * -x2 + 1.0F / 362880.0F;
    s = s * -x2 + 1.0F / 5040.0F;
    s = s * -x2 + 1.0F / 120.0F;
    s = s * -x2 + 1.0F / 6.0F;
    s = s * -x2 + 1.0F;
    // Signs alternate: s(x) = x (1 - x^2/6 + x^4/120 - ...). The Horner above
    // computes 1 - x2 (1/6 - x2 (1/120 - ...)) via the negated multiplier.
    const float sin_x = s * x;
    float c = 1.0F / 479001600.0F;
    c = c * -x2 + 1.0F / 3628800.0F;
    c = c * -x2 + 1.0F / 40320.0F;
    c = c * -x2 + 1.0F / 720.0F;
    c = c * -x2 + 1.0F / 24.0F;
    c = c * -x2 + 0.5F;
    c = c * -x2 + 1.0F;
    const float cos_x = c;
    switch (q) {
    case 0: return {sin_x, cos_x};
    case 1: return {cos_x, -sin_x};
    case 2: return {-sin_x, -cos_x};
    default: return {-cos_x, sin_x};
    }
}

namespace scatter_detail {

glm::quat tilt_from_y(const glm::vec3& up) {
    // q = (1 + Y.u, Y x u) normalised: the half-way rotation (shortest arc).
    const float w = 1.0F + up.y;
    if (w < 1e-6F) return {0.0F, 1.0F, 0.0F, 0.0F}; // u = -Y: half turn about X
    const float x = up.z;
    const float z = -up.x;
    const float inv = 1.0F / std::sqrt(w * w + x * x + z * z);
    return {w * inv, x * inv, 0.0F, z * inv};
}

glm::quat basis_quat(const glm::vec3& x, const glm::vec3& y, const glm::vec3& z) {
    // Shepperd's method (largest diagonal term first) on the rotation matrix
    // with columns x, y, z: only + - * / and sqrt.
    const float m00 = x.x, m11 = y.y, m22 = z.z;
    const float trace = m00 + m11 + m22;
    glm::quat q;
    if (trace > 0.0F) {
        const float s = std::sqrt(trace + 1.0F) * 2.0F;
        q = {0.25F * s, (y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s};
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0F + m00 - m11 - m22) * 2.0F;
        q = {(y.z - z.y) / s, 0.25F * s, (y.x + x.y) / s, (z.x + x.z) / s};
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0F + m11 - m00 - m22) * 2.0F;
        q = {(z.x - x.z) / s, (y.x + x.y) / s, 0.25F * s, (z.y + y.z) / s};
    } else {
        const float s = std::sqrt(1.0F + m22 - m00 - m11) * 2.0F;
        q = {(x.y - y.x) / s, (z.x + x.z) / s, (z.y + y.z) / s, 0.25F * s};
    }
    const float inv = 1.0F / std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return {q.w * inv, q.x * inv, q.y * inv, q.z * inv};
}

bool ground_ok(const ScatterStyle& style, const GroundSample& g) {
    if (g.height < style.height_m.x || g.height > style.height_m.y) return false;
    const glm::vec3 n = unit_or(g.normal, glm::vec3(0.0F, 1.0F, 0.0F));
    // slope >= lo  <=>  n.y <= cos(lo); slope <= hi  <=>  n.y >= cos(hi).
    constexpr float eps = 1e-6F; // keep exactly-at-the-limit flats
    const float lo = glm::clamp(style.slope_deg.x, 0.0F, 180.0F);
    const float hi = glm::clamp(style.slope_deg.y, 0.0F, 180.0F);
    return n.y <= cos_deg(lo) + eps && n.y >= cos_deg(hi) - eps;
}

ScatterPlacement place(const ScatterStyle& style, const glm::vec3& ground_pos, const glm::vec3& normal,
                       const glm::quat& base, const PlacementDraws& d) {
    const glm::vec3 y(0.0F, 1.0F, 0.0F);
    const float a = glm::clamp(style.align_to_normal, 0.0F, 1.0F);
    const glm::vec3 n = unit_or(normal, y);
    const glm::vec3 up = unit_or(y * (1.0F - a) + n * a, y);
    const float lo = std::min(style.scale_range.x, style.scale_range.y);
    const float hi = std::max(style.scale_range.x, style.scale_range.y);
    ScatterPlacement p;
    p.scale = lo * (1.0F - d.scale) + hi * d.scale;
    p.rotation = tilt_from_y(up) * base;
    p.position = ground_pos + up * (style.base_offset * p.scale);
    p.mirrored = d.mirror < style.mirror;
    return p;
}

std::int64_t SpacingGrid::cell_of(float v) const {
    const float c = std::floor(v / r_);
    constexpr float lim = 1.0e15F;
    return static_cast<std::int64_t>(std::clamp(c, -lim, lim));
}

std::uint64_t SpacingGrid::cell_key(std::int64_t x, std::int64_t y, std::int64_t z) const {
    return mix(mix(static_cast<std::uint64_t>(x), static_cast<std::uint64_t>(y)), static_cast<std::uint64_t>(z));
}

bool SpacingGrid::fits(const glm::vec3& p) const {
    if (!active()) return true;
    const std::int64_t cx = cell_of(p.x);
    const std::int64_t cy = use_y_ ? cell_of(p.y) : 0;
    const std::int64_t cz = cell_of(p.z);
    const float r2 = r_ * r_;
    const std::int64_t ylo = use_y_ ? -1 : 0;
    const std::int64_t yhi = use_y_ ? 1 : 0;
    for (std::int64_t dy = ylo; dy <= yhi; ++dy) {
        for (std::int64_t dz = -1; dz <= 1; ++dz) {
            for (std::int64_t dx = -1; dx <= 1; ++dx) {
                const auto it = cells_.find(cell_key(cx + dx, cy + dy, cz + dz));
                if (it == cells_.end()) continue;
                for (const std::uint32_t i : it->second) {
                    const glm::vec3 q = points_[i];
                    const float ex = q.x - p.x;
                    const float ez = q.z - p.z;
                    const float ey = use_y_ ? q.y - p.y : 0.0F;
                    if (ex * ex + ey * ey + ez * ez < r2) return false;
                }
            }
        }
    }
    return true;
}

void SpacingGrid::insert(const glm::vec3& p) {
    if (!active()) return;
    cells_[cell_key(cell_of(p.x), use_y_ ? cell_of(p.y) : 0, cell_of(p.z))].push_back(
        static_cast<std::uint32_t>(points_.size()));
    points_.push_back(p);
}

} // namespace scatter_detail

} // namespace engine::scene
