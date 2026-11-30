// The vista world pass (ROADMAP R27.1): continental noise, uplift belts and
// stream-power erosion — the one solve every tile of a world shares, GPU or
// CPU. See include/engine/terrain/world_map.hpp for the model, its
// citations and why it is deterministic.

#include "engine/terrain/world_map.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "engine/terrain/generator.hpp"
#include "noise.hpp"
#include "parallel_rows.hpp"

namespace engine::terrain {

namespace {

using detail::fbm;
using detail::GradientNoise;

// Stream-power constants in texel units (cell = 1, a texel drains area 1).
// At steady state a channel's slope is U / (K sqrt(A)): with these, a
// hillslope texel stands at slope ~1 per texel before diffusion and a river
// draining 10^4 texels at ~0.01 — the contrast that makes sharp divides
// between smooth valleys once the heights are rescaled to the relief.
constexpr float k_dt = 0.5F;
constexpr float k_erodibility = 0.15F;
constexpr float k_hillslope_diffusion = 0.4F;
constexpr float k_fill = 1e-3F;
// Continental noise below this is the base level (an outlet).
constexpr float k_base_level_continent = -0.3F;
// Relative jitter of the routing slopes (see flow_row).
constexpr float k_receiver_jitter = 0.6F;

// Continental noise wavelength and the uplift belts' (metres).
constexpr float k_continent_wavelength_m = 24000.0F;
constexpr float k_belt_wavelength_m = 20000.0F;

// log2 from IEEE arithmetic only (std::log2 is not correctly rounded and
// differs between C libraries): x = m 2^e exactly (frexp), m in
// [sqrt(1/2), sqrt(2)), then ln m = 2 atanh(t), t = (m - 1) / (m + 1), as
// an odd series to t^9 (|t| < 0.172: error < 1e-8, below float precision).
[[nodiscard]] float exact_log2(float x) {
    int e = 0;
    float m = std::frexp(x, &e); // exact
    if (m < 0.70710678F) {
        m *= 2.0F; // exact
        --e;
    }
    const float t = (m - 1.0F) / (m + 1.0F);
    const float t2 = t * t;
    const float series =
        t * (1.0F + t2 * (1.0F / 3.0F + t2 * (0.2F + t2 * (1.0F / 7.0F + t2 * (1.0F / 9.0F)))));
    return static_cast<float>(e) + 2.0F * series * 1.44269504F;
}

[[nodiscard]] std::size_t idx(std::uint32_t res, std::int32_t x, std::int32_t z) {
    return static_cast<std::size_t>(z) * res + static_cast<std::size_t>(x);
}

[[nodiscard]] bool on_border(std::uint32_t res, std::int32_t x, std::int32_t z) {
    const auto last = static_cast<std::int32_t>(res) - 1;
    return x == 0 || z == 0 || x == last || z == last;
}

// Multiple-flow-direction routing (Freeman 1991, "Calculating catchment
// area with divergent flow based on a regular grid"; Holmgren 1994): water
// leaves a texel toward every lower neighbour, in proportion to slope^2.
// Single-receiver D8 routing draws straight, axis-aligned channels and
// parallel combs on uniform slopes; MFD drains isotropically. A fixed
// per-texel, per-direction jitter of the slopes (an integer hash) breaks the
// remaining ties; it does not change over time, so it is folded with the
// direction's 1 / distance into `slope_scale` once (world_initial_state).

[[nodiscard]] bool is_outlet(const StreamPowerState& s, std::size_t i, std::int32_t x,
                             std::int32_t z) {
    return on_border(s.resolution, x, z) || s.uplift[i] < 0.0F;
}

// 1. Each texel's normalised outflow weights (8 per texel, summing to 1)
// and the reciprocal of their raw total (0: a pit, a flat or an outlet,
// which routes nothing on).
void flow_row(StreamPowerState& s, std::int32_t z) {
    const std::uint32_t res = s.resolution;
    const auto n = static_cast<std::int32_t>(res);
    for (std::int32_t x = 0; x < n; ++x) {
        const std::size_t i = idx(res, x, z);
        float* w = &s.weights[i * 8];
        float total = 0.0F;
        const bool outlet = is_outlet(s, i, x, z);
        for (std::uint32_t k = 0; k < 8; ++k) {
            w[k] = 0.0F;
            if (outlet) continue;
            const glm::ivec2 o = stream_power_offsets[k];
            const float drop = s.height[i] - s.height[idx(res, x + o.x, z + o.y)];
            if (!(drop > 0.0F)) continue;
            const float slope = drop * s.slope_scale[i * 8 + k];
            w[k] = slope * slope;
            total += w[k];
        }
        const float inv = total > 0.0F ? 1.0F / total : 0.0F;
        for (std::uint32_t k = 0; k < 8; ++k) w[k] *= inv;
        s.inv_flow[i] = inv;
    }
}

// 2. One drainage sweep: each texel's own area plus its donors' shares of
// what they drained on the previous sweep (read `area`, write `scratch`).
void drainage_row(StreamPowerState& s, std::int32_t z) {
    const std::uint32_t res = s.resolution;
    const auto n = static_cast<std::int32_t>(res);
    for (std::int32_t x = 0; x < n; ++x) {
        float a = 1.0F;
        for (std::uint32_t k = 0; k < 8; ++k) {
            const glm::ivec2 o = stream_power_offsets[k];
            const std::int32_t nx = x + o.x;
            const std::int32_t nz = z + o.y;
            if (nx < 0 || nz < 0 || nx >= n || nz >= n) continue;
            // The neighbour's direction toward this texel is the opposite
            // offset (codes k and 7 - k are negatives).
            const std::size_t j = idx(res, nx, nz);
            a += s.area[j] * s.weights[j * 8 + (7U - k)];
        }
        s.scratch[idx(res, x, z)] = a;
    }
}

// 3. Implicit stream-power height update (Braun & Willett 2013) over the
// MFD receivers, against their previous heights (Jacobi form, as Schott et
// al. 2023): dh/dt = -K sqrt(A) sum_k w_k (h - h_k) / d_k, so
//   h' = (h* + sum_k c_k h_k) / (1 + sum_k c_k),  c_k = dt K sqrt(A) w_k / d_k
// with h* the height after uplift and hillslope diffusion. Depressions fill
// to their spill point; outlets are the base level (read `height`, write
// `scratch`).
void height_row(StreamPowerState& s, const StreamPowerStep& k, std::int32_t z) {
    const std::uint32_t res = s.resolution;
    const auto n = static_cast<std::int32_t>(res);
    for (std::int32_t x = 0; x < n; ++x) {
        const std::size_t i = idx(res, x, z);
        if (is_outlet(s, i, x, z)) {
            s.scratch[i] = 0.0F;
            continue;
        }
        const float h = s.height[i];
        const float hl = s.height[idx(res, x - 1, z)];
        const float hr = s.height[idx(res, x + 1, z)];
        const float ht = s.height[idx(res, x, z - 1)];
        const float hb = s.height[idx(res, x, z + 1)];
        const float lap = ((hl + hr) + (ht + hb)) - 4.0F * h;
        const float base = h + k.uplift_dt * s.uplift[i] + k.diffusion * lap;
        float out = 0.0F;
        if (s.inv_flow[i] == 0.0F) {
            // A pit (or flat): rise to just above the lowest neighbour.
            float lowest = std::numeric_limits<float>::max();
            for (const glm::ivec2 o : stream_power_offsets) {
                lowest = std::min(lowest, s.height[idx(res, x + o.x, z + o.y)]);
            }
            out = std::max(base, lowest + k.fill);
        } else {
            const float scale = k.erode_dt * std::sqrt(s.area[i]);
            float sum_c = 0.0F;
            float sum_ch = 0.0F;
            for (std::uint32_t d = 0; d < 8; ++d) {
                const glm::ivec2 o = stream_power_offsets[d];
                const float inv_d = (o.x != 0 && o.y != 0) ? 0.70710678F : 1.0F;
                const float c = scale * s.weights[i * 8 + d] * inv_d;
                sum_c += c;
                sum_ch += c * s.height[idx(res, x + o.x, z + o.y)];
            }
            out = (base + sum_ch) / (1.0F + sum_c);
        }
        s.scratch[i] = out;
    }
}

// One axis of the binomial filter, edges clamped (deterministic: each texel
// reads only the input copy).
void smooth_binomial(std::vector<float>& field, std::uint32_t res, bool along_x) {
    const std::vector<float> in = field;
    const auto last = static_cast<std::int32_t>(res) - 1;
    detail::parallel_rows(res, [&](std::uint32_t zu) {
        const auto z = static_cast<std::int32_t>(zu);
        for (std::int32_t x = 0; x <= last; ++x) {
            const auto at = [&](std::int32_t o) {
                const std::int32_t ax = along_x ? std::clamp(x + o, 0, last) : x;
                const std::int32_t az = along_x ? z : std::clamp(z + o, 0, last);
                return in[idx(res, ax, az)];
            };
            field[idx(res, x, z)] =
                ((at(-2) + at(2)) + 4.0F * (at(-1) + at(1)) + 6.0F * at(0)) * 0.0625F;
        }
    });
}

} // namespace

StreamPowerStep stream_power_step(const VistaParams& params) {
    StreamPowerStep k;
    const float erodibility = k_erodibility * params.stream_power_k;
    k.erode_dt = k_dt * erodibility;
    k.diffusion = k_dt * k_hillslope_diffusion;
    k.uplift_dt = k_dt;
    k.fill = k_fill;
    return k;
}

StreamPowerState world_initial_state(const VistaParams& params) {
    StreamPowerState s;
    const std::uint32_t res = std::max(params.world_resolution, 3U);
    s.resolution = res;
    const std::size_t n = static_cast<std::size_t>(res) * res;
    s.height.assign(n, 0.0F);
    s.uplift.assign(n, 0.0F);
    s.area.assign(n, 1.0F);
    s.inv_flow.assign(n, 0.0F);
    s.weights.assign(n * 8, 0.0F);
    s.slope_scale.resize(n * 8);
    for (std::size_t i = 0; i < n; ++i) {
        const std::uint32_t seed = detail::hash_u32(static_cast<std::uint32_t>(i) ^ 0x9E3779B9U);
        for (std::uint32_t k = 0; k < 8; ++k) {
            const glm::ivec2 o = stream_power_offsets[k];
            const float inv_d = (o.x != 0 && o.y != 0) ? 0.70710678F : 1.0F;
            const float jitter =
                1.0F + k_receiver_jitter * detail::hash_unit(detail::hash_u32(seed + k));
            s.slope_scale[i * 8 + k] = inv_d * jitter;
        }
    }
    s.scratch.assign(n, 0.0F);

    const GradientNoise noise(noise_permutation(params.world_seed));
    const float cell = params.world_size_m / static_cast<float>(res - 1);
    const float centre = static_cast<float>(res - 1) * 0.5F;
    const float to_continent = cell / k_continent_wavelength_m;
    const float to_belt = cell / k_belt_wavelength_m;
    const float uplift = std::max(params.uplift, 0.0F);
    detail::parallel_rows(res, [&](std::uint32_t z) {
        for (std::uint32_t x = 0; x < res; ++x) {
            const glm::vec2 t(static_cast<float>(x) - centre, static_cast<float>(z) - centre);
            const glm::vec2 q = t * to_continent;
            // Domain-warped continental FBM.
            const glm::vec2 warp(fbm(noise, q + glm::vec2(17.3F, 3.1F), 4, 2.0F, 0.5F),
                                 fbm(noise, q + glm::vec2(-6.7F, 11.9F), 4, 2.0F, 0.5F));
            const glm::vec2 wq = q + 0.7F * warp;
            const float continent = fbm(noise, wq, 5, 2.0F, 0.5F);
            // Ridged belts along the noise's zero set: long, branching ranges.
            const glm::vec2 bq = t * to_belt + 0.5F * warp + glm::vec2(41.0F, -23.0F);
            const float belt_noise = 1.0F - std::abs(fbm(noise, bq, 3, 2.0F, 0.5F));
            const float belt = glm::smoothstep(0.35F, 0.9F, belt_noise);
            const float land = glm::smoothstep(-0.45F, 0.15F, continent);
            // Uplift fades out toward the base-level border.
            const float edge = std::min(std::min(t.x + centre, centre - t.x),
                                        std::min(t.y + centre, centre - t.y)) /
                               centre;
            const float rim = glm::smoothstep(0.0F, 0.18F, edge);
            const float mask = glm::clamp((0.06F + 0.94F * belt) * land * rim * uplift, 0.0F, 1.0F);
            const std::size_t i = static_cast<std::size_t>(z) * res + x;
            // Low continent is the base level (Cordonnier et al.'s sea
            // mask): ranges drain into nearby lowlands, not all to the border.
            s.uplift[i] = continent < k_base_level_continent ? -1.0F : mask;
            // Initial relief: gentle, but rough enough to seed a network.
            s.height[i] = 1.5F + continent + 4.0F * mask;
        }
    });
    return s;
}

void stream_power_iterate(StreamPowerState& s, const StreamPowerStep& k) {
    const std::uint32_t res = s.resolution;
    detail::parallel_rows(res, [&](std::uint32_t z) {
        flow_row(s, static_cast<std::int32_t>(z));
    });
    for (std::uint32_t sweep = 0; sweep < stream_power_drainage_sweeps; ++sweep) {
        detail::parallel_rows(res, [&](std::uint32_t z) {
            drainage_row(s, static_cast<std::int32_t>(z));
        });
        std::swap(s.area, s.scratch);
    }
    detail::parallel_rows(res, [&](std::uint32_t z) {
        height_row(s, k, static_cast<std::int32_t>(z));
    });
    std::swap(s.height, s.scratch);
}

WorldMap finish_world_map(const VistaParams& params, const StreamPowerState& s) {
    WorldMap map;
    const std::uint32_t res = s.resolution;
    const std::size_t n = static_cast<std::size_t>(res) * res;
    map.resolution = res;
    map.size_m = params.world_size_m;
    map.height.resize(n);
    map.uplift.resize(n);
    map.drainage.resize(n);
    map.ridge.resize(n);

    float top = 0.0F;
    float wettest = 1.0F;
    for (std::size_t i = 0; i < n; ++i) {
        top = std::max(top, s.height[i]);
        wettest = std::max(wettest, s.area[i]);
    }
    const float scale = top > 0.0F ? params.relief_m / top : 0.0F;
    const float inv_log_area = 1.0F / std::max(exact_log2(wettest), 1.0F);
    for (std::size_t i = 0; i < n; ++i) {
        map.height[i] = std::max(s.height[i], 0.0F) * scale;
        map.uplift[i] = std::max(s.uplift[i], 0.0F); // outlets are < 0
        map.drainage[i] = glm::clamp(exact_log2(s.area[i]) * inv_log_area, 0.0F, 1.0F);
    }
    map.max_height = top * scale;

    // The simulation leaves one-texel channels and flat lake fills; at tile
    // scale a cubic would draw them as grooves and terraces. A separable
    // binomial [1 4 6 4 1] / 16 filter (~1 texel sigma; tiles then sample
    // with a cubic B-spline, which smooths a little more) keeps the valleys
    // and divides and leaves the fine channels to the tile's own erosion.
    smooth_binomial(map.height, res, true);
    smooth_binomial(map.height, res, false);
    smooth_binomial(map.drainage, res, true);
    smooth_binomial(map.drainage, res, false);

    // Ridge lines: convex (negative Laplacian at a 2-texel spacing, which
    // spans a divide) and dry, weighted toward the high ground.
    const auto last = static_cast<std::int32_t>(res) - 1;
    const float inv_relief = params.relief_m > 0.0F ? 1.0F / params.relief_m : 0.0F;
    detail::parallel_rows(res, [&](std::uint32_t zu) {
        const auto z = static_cast<std::int32_t>(zu);
        for (std::int32_t x = 0; x <= last; ++x) {
            const auto at = [&](std::int32_t ax, std::int32_t az) {
                return map.height[idx(res, std::clamp(ax, 0, last), std::clamp(az, 0, last))];
            };
            const float h = at(x, z);
            const float lap = (at(x - 2, z) + at(x + 2, z) + at(x, z - 2) + at(x, z + 2)) - 4.0F * h;
            const float convex = glm::smoothstep(0.0F, 0.04F, -lap * inv_relief);
            const std::size_t i = idx(res, x, z);
            const float dry = 1.0F - map.drainage[i];
            map.ridge[i] = convex * dry * dry * glm::smoothstep(0.05F, 0.45F, h * inv_relief);
        }
    });
    return map;
}

WorldMap build_world_map(const VistaParams& params, const std::atomic<bool>* cancel) {
    StreamPowerState state = world_initial_state(params);
    const StreamPowerStep step = stream_power_step(params);
    for (std::uint32_t it = 0; it < params.stream_power_steps; ++it) {
        if ((it & 15U) == 0 && cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
            return {};
        }
        stream_power_iterate(state, step);
    }
    return finish_world_map(params, state);
}

bool same_world(const VistaParams& a, const VistaParams& b) {
    return a.world_seed == b.world_seed && a.world_size_m == b.world_size_m &&
           a.world_resolution == b.world_resolution && a.relief_m == b.relief_m &&
           a.uplift == b.uplift && a.stream_power_steps == b.stream_power_steps &&
           a.stream_power_k == b.stream_power_k;
}

} // namespace engine::terrain
