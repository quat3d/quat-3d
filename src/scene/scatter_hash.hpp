#pragma once

// Content hashes of the R9.5 scatter data (private): the parts of
// scatter_system's regeneration key that come from the components.

#include "engine/scene/scatter_domains.hpp"
#include "fnv_hash.hpp"

namespace engine::scene {

inline void hash_vec2(Fnv64& h, const glm::vec2& v) {
    h.f32(v.x);
    h.f32(v.y);
}

inline void hash_vec3(Fnv64& h, const glm::vec3& v) {
    h.f32(v.x);
    h.f32(v.y);
    h.f32(v.z);
}

inline void hash_curve_ref(Fnv64& h, const ScatterCurveRef& r) {
    h.u32(r.network);
    h.u32(r.spline);
}

inline void hash_scatter_curve(Fnv64& h, const ScatterCurve& c) {
    hash_curve_ref(h, c.source);
    h.u32(static_cast<std::uint32_t>(c.pattern));
    h.f32(c.spacing);
    h.f32(c.min_spacing);
    h.f32(c.jitter);
    h.f32(c.phase);
    h.u32(c.fit_to_ends ? 1U : 0U);
    h.f32(c.start_margin);
    h.f32(c.end_margin);
    h.u64(c.bands.size());
    for (const ScatterBand& b : c.bands) {
        hash_vec2(h, b.across);
        h.u32(b.relative ? 1U : 0U);
        h.f32(b.spacing_scale);
        h.f32(b.phase);
    }
    h.u32(static_cast<std::uint32_t>(c.align));
    h.f32(c.yaw_jitter_deg);
    h.u32(c.skip_tags);
}

inline void hash_scatter_surface(Fnv64& h, const ScatterSurface& s) {
    h.str(s.mesh);
    h.f32(s.density);
    h.f32(s.min_spacing);
    hash_vec2(h, s.normal_deg);
}

inline void hash_scatter_mask(Fnv64& h, const ScatterMask& m) {
    h.u32(static_cast<std::uint32_t>(m.kind));
    h.u32(static_cast<std::uint32_t>(m.mode));
    hash_curve_ref(h, m.curve);
    h.f32(m.distance);
    h.f32(m.width_factor);
    h.u64(m.polygon.size());
    for (const glm::vec2& p : m.polygon) hash_vec2(h, p);
    hash_vec3(h, m.centre);
    hash_vec3(h, m.half_extents);
    h.f32(m.yaw_deg);
    h.f32(m.radius);
    h.u32(m.channel);
    hash_vec2(h, m.range);
}

inline void hash_scatter_stroke(Fnv64& h, const ScatterStroke& s) {
    h.u32(static_cast<std::uint32_t>(s.op));
    hash_vec2(h, s.centre);
    h.f32(s.radius);
    h.f32(s.density);
    h.f32(s.strength);
    h.u32(s.seed);
}

} // namespace engine::scene
