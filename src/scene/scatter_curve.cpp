// Curve-domain scatter (ROADMAP R9.5): placements along G18 splines and
// curve-network edges. See include/engine/scene/scatter_domains.hpp.
//
// Spacing follows engine_spline's SpacingOptions (sample_by_spacing): a
// phase, and fit_to_ends stretching the spacing so placements land on both
// ends (fence posts at segment ends). Regular placements are jittered by up
// to half a spacing each way (stratified 1D sampling); the 1D Poisson pattern
// draws each gap uniformly from [min_spacing, 2 spacing - min_spacing], the
// gap law of a 1D random sequential process with a hard core (mean gap =
// spacing). Frames come from engine_spline (up-locked, or rotation-minimising
// by the double-reflection method of Wang, Jüttler, Zheng & Liu 2008).
//
// Deterministic across platforms: + - * / sqrt only, no contraction.

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "engine/spline/frames.hpp"
#include "scatter_random.hpp"

namespace engine::scene {

using namespace scatter_detail;

namespace {

// `phase` folded into [0, spacing).
[[nodiscard]] float wrap_phase(float phase, float spacing) {
    if (!std::isfinite(phase)) return 0.0F;
    const float k = std::floor(phase / spacing);
    const float r = phase - k * spacing;
    return std::clamp(r, 0.0F, spacing);
}

// Moves each regular sample by up to +-jitter/2 spacings. Pinned samples stay:
// both ends of a fitted range (fence posts), and a sample exactly on a network
// node (pin_a / pin_b), so the node de-dupe in curve_placements still sees it.
void jitter_regular(std::vector<float>& ds, const ScatterCurve& c, float a, float b, float spacing,
                    bool closed_loop, bool pinned_ends, bool pin_a, bool pin_b, std::uint64_t stream) {
    const float j = std::isfinite(c.jitter) ? std::clamp(c.jitter, 0.0F, 1.0F) : 0.0F;
    if (j <= 0.0F) return;
    const float span = b - a;
    for (std::size_t k = 0; k < ds.size(); ++k) {
        if (pinned_ends && (k == 0 || k + 1 == ds.size())) continue;
        if ((pin_a && ds[k] == a) || (pin_b && ds[k] == b)) continue;
        const float u = unit_from_bits(splitmix64(mix(stream, k) ^ 0x7177E5ULL));
        float d = ds[k] + j * (u - 0.5F) * spacing;
        if (closed_loop) {
            if (d < a) d += span;
            if (d >= b) d -= span;
        } else {
            d = std::clamp(d, a, b);
        }
        ds[k] = d;
    }
    if (closed_loop) std::sort(ds.begin(), ds.end());
}

} // namespace

std::vector<float> curve_distances(const ScatterCurve& c, float a, float b, float spacing, float phase,
                                   bool closed_loop, std::uint64_t stream, std::size_t limit, bool pin_a,
                                   bool pin_b) {
    std::vector<float> ds;
    if (!(spacing > 0.0F) || !std::isfinite(spacing) || !std::isfinite(a) || !std::isfinite(b) || b < a ||
        limit == 0) {
        return ds;
    }
    const float span = b - a;
    // A zero-length range (coincident points, or margins that leave a single
    // point) holds one placement; a zero-length closed loop holds none. Both
    // ends of it are the same point, so the patterns below would stack two.
    if (!(span > 0.0F)) {
        if (!closed_loop) ds.push_back(a);
        return ds;
    }
    if (c.pattern == ScatterCurvePattern::regular) {
        if (c.fit_to_ends) {
            auto n = static_cast<std::size_t>(std::max(1.0F, std::round(span / spacing)));
            const std::size_t count_cap = closed_loop ? limit : limit - 1;
            if (count_cap == 0) return {a};
            n = std::min(n, count_cap);
            const std::size_t count = closed_loop ? n : n + 1;
            ds.reserve(count);
            for (std::size_t k = 0; k < count; ++k) {
                ds.push_back(a + span * (static_cast<float>(k) / static_cast<float>(n)));
            }
            if (!closed_loop) ds.back() = b; // exactly on the end node
            jitter_regular(ds, c, a, b, spacing, closed_loop, true, pin_a, pin_b, stream);
            return ds;
        }
        const float start = (closed_loop || phase < 0.0F) ? wrap_phase(phase, spacing) : phase;
        for (std::size_t k = 0; ds.size() < limit; ++k) {
            const float d = a + (start + static_cast<float>(k) * spacing);
            if (closed_loop ? d >= b : d > b) break;
            ds.push_back(d);
        }
        jitter_regular(ds, c, a, b, spacing, closed_loop, false, pin_a, pin_b, stream);
        return ds;
    }

    // 1D Poisson.
    const float m = std::isfinite(c.min_spacing) ? std::clamp(c.min_spacing, 0.0F, spacing) : 0.0F;
    const float spread = 2.0F * (spacing - m);
    const auto gap = [&](std::size_t k) {
        return m + spread * unit_from_bits(splitmix64(mix(stream, k) ^ 0x9A55ULL));
    };
    if (c.fit_to_ends) {
        auto n = static_cast<std::size_t>(std::max(1.0F, std::round(span / spacing)));
        n = std::min(n, closed_loop ? limit : std::max<std::size_t>(limit, 2) - 1);
        std::vector<float> gaps(n);
        float total = 0.0F;
        for (std::size_t k = 0; k < n; ++k) {
            gaps[k] = gap(k);
            total += gaps[k];
        }
        const float scale = total > 0.0F ? span / total : 0.0F;
        float d = a;
        ds.push_back(a);
        for (std::size_t k = 0; k + 1 < n; ++k) {
            d += gaps[k] * scale;
            ds.push_back(std::min(d, b));
        }
        if (!closed_loop && n >= 1 && ds.size() < limit) ds.push_back(b);
        return ds;
    }
    float d = a + ((closed_loop || phase < 0.0F) ? wrap_phase(phase, spacing) : phase);
    for (std::size_t k = 0; ds.size() < limit; ++k) {
        if (closed_loop ? d >= b : d > b) break;
        ds.push_back(d);
        d += gap(k);
        if (!(d > ds.back())) break; // a zero spacing (m = spacing = 0 is refused above)
    }
    return ds;
}

std::vector<ScatterPlacement> curve_placements(const ScatterCurve& c, std::span<const ScatterCurveRange> ranges,
                                               const ScatterStyle& style, std::uint32_t seed,
                                               const ScatterGround& ground, const ScatterMaskSet& masks,
                                               std::size_t limit) {
    std::vector<ScatterPlacement> out;
    const glm::vec3 world_up(0.0F, 1.0F, 0.0F);
    const std::vector<ScatterBand> default_bands = {ScatterBand{}};
    const std::span<const ScatterBand> bands =
        c.bands.empty() ? std::span<const ScatterBand>(default_bands)
                        : std::span<const ScatterBand>(c.bands).first(std::min(c.bands.size(), k_scatter_max_bands));
    const float start_margin = std::isfinite(c.start_margin) ? std::max(c.start_margin, 0.0F) : 0.0F;
    const float end_margin = std::isfinite(c.end_margin) ? std::max(c.end_margin, 0.0F) : 0.0F;
    const float yaw_jitter = std::isfinite(c.yaw_jitter_deg) ? std::clamp(c.yaw_jitter_deg, 0.0F, 180.0F) : 0.0F;
    // (node, band) pairs that already hold a placement.
    std::set<std::pair<std::uint32_t, std::size_t>> nodes_done;

    for (const ScatterCurveRange& r : ranges) {
        if (r.curve == nullptr || r.curve->empty() || out.size() >= limit) continue;
        const spline::Curve& curve = *r.curve;
        const float top = curve.max_param();
        const float t0 = std::clamp(std::min(r.t0, r.t1), 0.0F, top);
        // A closed curve's piece may run over the seam (t1 > max_param, at
        // most one lap); sample_at wraps distances past the length.
        const float t1 = std::clamp(std::max(r.t0, r.t1), 0.0F, curve.closed() ? t0 + top : top);
        const float d0 = curve.distance_at(t0);
        const float d1 = t1 > top ? curve.length() + curve.distance_at(t1 - top)
                                  : (t1 == top ? curve.length() : curve.distance_at(t1));
        const float a = d0 + start_margin;
        const float b = d1 - end_margin;
        const bool closed_loop = curve.closed() && t0 == 0.0F && t1 == top && start_margin == 0.0F &&
                                 end_margin == 0.0F;
        for (std::size_t bi = 0; bi < bands.size() && out.size() < limit; ++bi) {
            const ScatterBand& band = bands[bi];
            const float scale = std::isfinite(band.spacing_scale) ? std::max(band.spacing_scale, 1e-3F) : 1.0F;
            const float spacing = c.spacing * scale;
            const float phase = c.phase + (std::isfinite(band.phase) ? band.phase : 0.0F);
            const std::uint64_t stream =
                mix(mix(mix(static_cast<std::uint64_t>(seed), k_stream_curve), r.key), bi);
            // Samples exactly on a network node keep their place, so the node
            // de-dupe below sees them (an unmargined end of a network edge).
            const bool pin_a = r.node_a != k_no_node && a == d0;
            const bool pin_b = r.node_b != k_no_node && b == d1;
            const std::vector<float> ds =
                curve_distances(c, a, b, spacing, phase, closed_loop, stream, limit, pin_a, pin_b);

            // Samples that survive the node and tag tests, with their index.
            std::vector<spline::CurveSample> samples;
            std::vector<std::size_t> index;
            samples.reserve(ds.size());
            for (std::size_t k = 0; k < ds.size(); ++k) {
                const float d = ds[k];
                const std::uint32_t node = d == d0 ? r.node_a : (d == d1 ? r.node_b : k_no_node);
                if (node != k_no_node && !nodes_done.insert({node, bi}).second) continue;
                const spline::CurveSample s = curve.sample_at(d);
                if ((s.tags & c.skip_tags) != 0U) continue;
                samples.push_back(s);
                index.push_back(k);
            }
            if (samples.empty()) continue;
            std::vector<spline::Frame> frames;
            if (c.align == ScatterAlign::frame) {
                frames = spline::frames(samples, spline::FrameMode::rotation_minimising);
            } else {
                frames.reserve(samples.size());
                for (const spline::CurveSample& s : samples) frames.push_back(spline::up_locked_frame(s));
            }

            for (std::size_t i = 0; i < frames.size() && out.size() < limit; ++i) {
                const spline::Frame& f = frames[i];
                const PlacementDraws dr = draws(mix(stream, index[i]));
                const float lo = std::min(band.across.x, band.across.y);
                const float hi = std::max(band.across.x, band.across.y);
                float off = lo + (hi - lo) * dr.across;
                if (band.relative) off = off * (f.width * 0.5F);
                const glm::vec3 p = f.position + f.right * off;

                GroundSample g{p.y, c.align == ScatterAlign::frame ? f.up : world_up};
                if (r.drape && ground.sample) {
                    const std::optional<GroundSample> hit = ground.sample(p.x, p.z);
                    if (!hit) continue; // no ground known here (yet)
                    g = *hit;
                }
                if (!ground_ok(style, g)) continue;
                const glm::vec3 at(p.x, g.height, p.z);
                if (!masks.empty() && !masks_accept(masks, at, ground)) continue;

                const float jitter_turns = (dr.yaw * 2.0F - 1.0F) * (yaw_jitter * (1.0F / 360.0F));
                if (c.align == ScatterAlign::frame) {
                    // The frame is the orientation: no ground tilt; lift along its up.
                    ScatterPlacement pl = place({.scale_range = style.scale_range, .base_offset = 0.0F, .mirror = style.mirror},
                                                at, world_up, glm::quat(1.0F, 0.0F, 0.0F, 0.0F), dr);
                    pl.rotation = basis_quat(f.tangent, f.up, f.right) * yaw_quat(jitter_turns);
                    pl.position = at + f.up * (style.base_offset * pl.scale);
                    out.push_back(pl);
                    continue;
                }
                glm::quat base(1.0F, 0.0F, 0.0F, 0.0F);
                if (c.align == ScatterAlign::tangent) {
                    const glm::vec3 t = unit_or(glm::vec3(f.tangent.x, 0.0F, f.tangent.z), glm::vec3(1.0F, 0.0F, 0.0F));
                    const glm::vec3 right(-t.z, 0.0F, t.x); // cross(t, +Y)
                    base = basis_quat(t, world_up, right) * yaw_quat(jitter_turns);
                } else if (style.random_yaw) {
                    base = yaw_quat(dr.yaw);
                }
                out.push_back(place(style, at, g.normal, base, dr));
            }
        }
    }
    return out;
}

} // namespace engine::scene
