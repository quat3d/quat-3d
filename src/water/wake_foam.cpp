// Interaction foam map (ROADMAP R16.3): stamps and the CPU reference of one
// frame's update. See include/engine/water/wake_foam.hpp;
// assets/shaders/ocean_wake.slang evaluates the same expressions.

#include "engine/water/wake_foam.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "geometry/det_math.hpp"

namespace engine::water {

namespace {

bool finite(glm::vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); }

} // namespace

void add_wake_body(WakeStamps& stamps, std::span<const WakeSegment> segments) {
    if (stamps.bodies.size() >= k_wake_max_bodies) return;
    WakeBodyGpu body;
    body.range.x = static_cast<std::uint32_t>(stamps.segments.size());
    glm::vec2 lo(0.0F);
    glm::vec2 hi(0.0F);
    for (const WakeSegment& s : segments) {
        if (stamps.segments.size() >= k_wake_max_segments) break;
        if (!finite(s.a) || !finite(s.b) || !(s.half_width > 0.0F) || !std::isfinite(s.half_width) ||
            !(s.intensity > 0.0F) || !std::isfinite(s.intensity)) {
            continue;
        }
        const glm::vec2 d = s.b - s.a;
        const float len2 = glm::dot(d, d);
        WakeSegmentGpu g;
        g.ad = glm::vec4(s.a, d);
        g.k = glm::vec4(len2 > 0.0F ? 1.0F / len2 : 0.0F, 1.0F / (s.half_width * s.half_width),
                        std::min(s.intensity, 1.0F), 0.0F);
        const glm::vec2 slo = glm::min(s.a, s.b) - glm::vec2(s.half_width);
        const glm::vec2 shi = glm::max(s.a, s.b) + glm::vec2(s.half_width);
        lo = body.range.y == 0 ? slo : glm::min(lo, slo);
        hi = body.range.y == 0 ? shi : glm::max(hi, shi);
        stamps.segments.push_back(g);
        ++body.range.y;
    }
    if (body.range.y == 0) return;
    body.bounds = glm::vec4(lo, hi);
    stamps.bodies.push_back(body);
}

glm::ivec2 wake_foam_origin(glm::vec2 camera_xz, std::uint32_t resolution) {
    const glm::vec2 t = glm::floor(camera_xz / k_wake_foam_texel_m);
    const auto half = static_cast<int>(resolution / 2);
    // Clamped far inside int range (a camera 4000 km out keeps its map).
    const glm::vec2 c = glm::clamp(t, glm::vec2(-1.6e7F), glm::vec2(1.6e7F));
    return glm::ivec2(static_cast<int>(c.x), static_cast<int>(c.y)) - glm::ivec2(half);
}

void bin_wake_bodies(const WakeStamps& stamps, glm::ivec2 origin, std::uint32_t n, std::uint32_t tile,
                     WakeTiles& out) {
    tile = std::max(tile, 1U);
    out.per_side = (n + tile - 1) / tile;
    const std::size_t tiles = static_cast<std::size_t>(out.per_side) * out.per_side;
    out.ranges.assign(tiles, glm::uvec2(0U));
    out.bodies.clear();
    if (n == 0) return;
    // Each hull's texel rectangle in the window: the texels whose centres
    // (origin + i + 0.5) * texel_m fall in its bounds, one texel wider each
    // way (float rounding never drops a texel the shader would stamp).
    const auto texels = [&](float lo, float hi, int o, int& first, int& last) {
        const double s = k_wake_foam_texel_m;
        const double a = std::ceil(static_cast<double>(lo) / s - 0.5) - o - 1.0;
        const double b = std::floor(static_cast<double>(hi) / s - 0.5) - o + 1.0;
        if (!(a <= b) || b < 0.0 || a > static_cast<double>(n) - 1.0) return false;
        first = static_cast<int>(std::max(a, 0.0));
        last = static_cast<int>(std::min(b, static_cast<double>(n) - 1.0));
        return true;
    };
    struct Rect {
        std::uint32_t body;
        int           tx0, tx1, tz0, tz1;
    };
    std::vector<Rect> rects;
    rects.reserve(stamps.bodies.size());
    const auto t = static_cast<int>(tile);
    for (std::uint32_t b = 0; b < stamps.bodies.size(); ++b) {
        const glm::vec4& bb = stamps.bodies[b].bounds;
        int i0 = 0, i1 = 0, j0 = 0, j1 = 0;
        if (!texels(bb.x, bb.z, origin.x, i0, i1) || !texels(bb.y, bb.w, origin.y, j0, j1)) continue;
        rects.push_back(Rect{b, i0 / t, i1 / t, j0 / t, j1 / t});
    }
    // Counts, then offsets, then the lists (bodies ascending per tile).
    for (const Rect& r : rects) {
        for (int tz = r.tz0; tz <= r.tz1; ++tz) {
            for (int tx = r.tx0; tx <= r.tx1; ++tx) ++out.ranges[static_cast<std::size_t>(tz) * out.per_side + static_cast<std::size_t>(tx)].y;
        }
    }
    std::uint32_t next = 0;
    for (glm::uvec2& r : out.ranges) {
        r.x = next;
        next += r.y;
        r.y = 0;
    }
    out.bodies.resize(next);
    for (const Rect& r : rects) {
        for (int tz = r.tz0; tz <= r.tz1; ++tz) {
            for (int tx = r.tx0; tx <= r.tx1; ++tx) {
                glm::uvec2& range = out.ranges[static_cast<std::size_t>(tz) * out.per_side + static_cast<std::size_t>(tx)];
                out.bodies[range.x + range.y++] = r.body;
            }
        }
    }
}

float wake_stamp_at(const WakeStamps& stamps, glm::vec2 p) {
    float best = 0.0F;
    for (const WakeBodyGpu& body : stamps.bodies) {
        if (p.x < body.bounds.x || p.y < body.bounds.y || p.x > body.bounds.z || p.y > body.bounds.w) continue;
        for (std::uint32_t s = body.range.x; s < body.range.x + body.range.y; ++s) {
            const WakeSegmentGpu& g = stamps.segments[s];
            const glm::vec2 rel = p - glm::vec2(g.ad.x, g.ad.y);
            const glm::vec2 d(g.ad.z, g.ad.w);
            const float t = std::clamp(glm::dot(rel, d) * g.k.x, 0.0F, 1.0F);
            const glm::vec2 q = rel - d * t;
            const float f = 1.0F - glm::dot(q, q) * g.k.y;
            if (f > 0.0F) best = std::max(best, g.k.z * f);
        }
    }
    return best;
}

void wake_foam_update(std::span<const float> previous, glm::ivec2 previous_origin, std::span<float> out,
                      glm::ivec2 origin, std::uint32_t n, float decay, const WakeStamps& stamps) {
    const std::size_t count = static_cast<std::size_t>(n) * n;
    if (out.size() < count) return;
    const auto in = static_cast<int>(n);
    const glm::ivec2 shift = origin - previous_origin;
    for (int j = 0; j < in; ++j) {
        for (int i = 0; i < in; ++i) {
            // The same world texel in last frame's window, or 0 outside it.
            const glm::ivec2 src = glm::ivec2(i, j) + shift;
            float prev = 0.0F;
            if (previous.size() >= count && src.x >= 0 && src.y >= 0 && src.x < in && src.y < in) {
                prev = previous[static_cast<std::size_t>(src.y) * n + static_cast<std::size_t>(src.x)];
            }
            const glm::ivec2 texel = origin + glm::ivec2(i, j);
            const glm::vec2 p = (glm::vec2(static_cast<float>(texel.x), static_cast<float>(texel.y)) + 0.5F) *
                                k_wake_foam_texel_m;
            out[static_cast<std::size_t>(j) * n + static_cast<std::size_t>(i)] =
                std::max(prev * decay, wake_stamp_at(stamps, p));
        }
    }
}

float wake_foam_decay(float dt_s, float tau_s) {
    if (!(dt_s > 0.0F)) return 1.0F;
    if (!(tau_s > 0.0F)) return 0.0F;
    return static_cast<float>(geometry::det::exp(-static_cast<double>(dt_s) / static_cast<double>(tau_s)));
}

} // namespace engine::water
