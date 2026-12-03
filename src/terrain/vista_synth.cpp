// Vista tile refinement on the CPU (ROADMAP R27.1): world map + ridged
// multifractal detail with derivative damping + the gully filter. The
// reference assets/shaders/lib/terrain_vista_common.slang mirrors op for op,
// bit for bit: every function that is not + - * (sin, cos, pow, sqrt, the
// per-texel divisions, smoothstep) comes from det_float.hpp, which the GPU
// mirrors in det_float.slang (#392).

#include "engine/terrain/vista_synth.hpp"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "det_float.hpp"
#include "noise.hpp"
#include "vista_eval.hpp"

// Every float operation rounds to float, as the GPU's: no excess precision
// (32-bit x87). The CPU tiles also assume flush-to-zero / denormals-are-zero
// are off on the thread that generates them (the default; the engine never
// sets them).
static_assert(FLT_EVAL_METHOD == 0, "vista_synth needs float arithmetic evaluated in float");

namespace engine::terrain {

namespace {

// IQ derivative damping (per (m/m)^2 of accumulated slope).
constexpr float k_damping = 1.6F;
// Mean of the normalised ridged sum, removed so detail sculpts the world
// surface instead of only raising it.
constexpr float k_ridged_mean = 0.3F;
constexpr float k_two_pi = 6.28318530718F;

// Uniform cubic B-spline weights at t in [0, 1) and their derivatives. C2
// continuous: an interpolating cubic (Catmull-Rom) is only C1, and its
// curvature jumps at every world texel would shade as bands across tiles
// that magnify the world 5-10x. The B-spline approximates (smooths by about
// half a texel), which the world map can afford.
constexpr float k_sixth = 1.0F / 6.0F;
void bspline(float t, std::array<float, 4>& w, std::array<float, 4>& d) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    const float u = 1.0F - t;
    w = {u * u * u * k_sixth, (3.0F * t3 - 6.0F * t2 + 4.0F) * k_sixth,
         (-3.0F * t3 + 3.0F * t2 + 3.0F * t + 1.0F) * k_sixth, t3 * k_sixth};
    d = {-0.5F * u * u, 1.5F * t2 - 2.0F * t, -1.5F * t2 + t + 0.5F, 0.5F * t2};
}

// The world at local metres `p` through the shape's constants (the GPU
// gets the same ones): height + gradient (bicubic), uplift, drainage,
// ridge (bilinear).
WorldSample world_at(const VistaShape& k, const WorldMap& map, glm::vec2 p) {
    WorldSample s;
    const auto last = static_cast<std::int32_t>(map.resolution) - 1;
    const float flast = static_cast<float>(last);
    const float u = glm::clamp(p.x * k.world_inv_cell + k.world_centre, 0.0F, flast);
    const float v = glm::clamp(p.y * k.world_inv_cell + k.world_centre, 0.0F, flast);
    const float fu = std::floor(u);
    const float fv = std::floor(v);
    const auto x0 = static_cast<std::int32_t>(fu);
    const auto z0 = static_cast<std::int32_t>(fv);
    const float tu = u - fu;
    const float tv = v - fv;
    const auto at = [&](const std::vector<float>& f, std::int32_t x, std::int32_t z) {
        return f[static_cast<std::size_t>(std::clamp(z, 0, last)) * map.resolution +
                 static_cast<std::size_t>(std::clamp(x, 0, last))];
    };
    std::array<float, 4> wx{};
    std::array<float, 4> dx{};
    std::array<float, 4> wz{};
    std::array<float, 4> dz{};
    bspline(tu, wx, dx);
    bspline(tv, wz, dz);
    float h = 0.0F;
    float hx = 0.0F;
    float hz = 0.0F;
    for (std::size_t b = 0; b < 4; ++b) {
        float row = 0.0F;
        float row_dx = 0.0F;
        for (std::size_t a = 0; a < 4; ++a) {
            const float sample = at(map.height, x0 - 1 + static_cast<std::int32_t>(a),
                                    z0 - 1 + static_cast<std::int32_t>(b));
            row += wx[a] * sample;
            row_dx += dx[a] * sample;
        }
        h += wz[b] * row;
        hx += wz[b] * row_dx;
        hz += dz[b] * row;
    }
    s.height = h;
    s.grad = glm::vec2(hx * k.world_inv_cell, hz * k.world_inv_cell);
    const auto bilinear = [&](const std::vector<float>& f) {
        const float r0 = at(f, x0, z0) * (1.0F - tu) + at(f, x0 + 1, z0) * tu;
        const float r1 = at(f, x0, z0 + 1) * (1.0F - tu) + at(f, x0 + 1, z0 + 1) * tu;
        return r0 * (1.0F - tv) + r1 * tv;
    };
    s.uplift = bilinear(map.uplift);
    s.ridge = bilinear(map.ridge);
    // Drainage through the same B-spline: bilinear magnification draws the
    // world's narrow channels as staircases.
    float a = 0.0F;
    for (std::size_t b = 0; b < 4; ++b) {
        float row = 0.0F;
        for (std::size_t c = 0; c < 4; ++c) {
            row += wx[c] * at(map.drainage, x0 - 1 + static_cast<std::int32_t>(c),
                              z0 - 1 + static_cast<std::int32_t>(b));
        }
        a += wz[b] * row;
    }
    s.drainage = a;
    return s;
}

// detail::fbm with its division by the amplitude total as detf::rcp, as the
// GPU computes it (terrain_vista_common.slang fbm_det).
[[nodiscard]] float fbm_det(const detail::GradientNoise& noise, glm::vec2 p, int octaves,
                            float lacunarity, float gain) {
    float value = 0.0F;
    float amplitude = 0.5F;
    float total = 0.0F;
    for (int i = 0; i < octaves; ++i) {
        value += amplitude * noise.sample(p);
        total += amplitude;
        p *= lacunarity;
        amplitude *= gain;
    }
    return value * detf::rcp(total);
}

} // namespace

VistaShape vista_shape(const TerrainParams& params, const WorldMap& world) {
    VistaShape k;
    const std::uint32_t res = std::max(params.resolution, 2U);
    k.noise_scale = noise_texel_scale(params);
    k.cell_m = params.tile_size_m / static_cast<float>(res - 1);
    k.noise_per_m = k.noise_scale / k.cell_m;
    k.origin_m = -0.5F * params.tile_size_m;
    k.warp = params.warp_strength * params.base_frequency;
    k.relief_m = params.vista.relief_m;
    k.inv_relief = k.relief_m > 0.0F ? 1.0F / k.relief_m : 0.0F;
    k.detail_m = params.vista.detail * params.vista.relief_m;
    k.sharpness = 1.0F + 3.0F * glm::clamp(params.vista.ridge_sharpness, 0.0F, 1.0F);
    k.damping = k_damping;
    k.gullies = params.vista.gullies;
    float wavelength = vista_gully_wavelength_texels * k.cell_m;
    for (std::size_t o = 0; o < vista_gully_octaves; ++o) {
        k.gully_wavelength_m[o] = wavelength;
        k.gully_inv_wavelength[o] = 1.0F / wavelength;
        wavelength *= 0.5F;
    }
    if (world.valid()) {
        const auto last = static_cast<float>(world.resolution - 1);
        k.world_inv_cell = last / world.size_m;
        k.world_centre = last * 0.5F;
    }
    k.octaves = params.octaves;
    k.lacunarity = params.lacunarity;
    k.gain = params.gain;
    return k;
}

VistaBlockLayout vista_block_layout(std::uint32_t tile_resolution) {
    VistaBlockLayout l;
    l.tile_resolution = std::max(tile_resolution, 3U);
    l.overlap = std::max((l.tile_resolution - 1) / 8, 2U);
    l.margin = std::max(l.overlap / 2, 2U);
    l.block_resolution = l.tile_resolution + 2 * (l.overlap + l.margin);
    l.half = static_cast<std::int32_t>((l.block_resolution - 1) / 2);
    return l;
}

float vista_block_weight(std::int32_t x, const VistaBlockLayout& l) {
    // a: 0 before the zone, 1 after it; the zone is centred on the tile's
    // middle texel. Exact at both ends (0 and 1), so a tile edge takes its
    // edge blocks with weight exactly 1.
    const auto middle = static_cast<std::int32_t>((l.tile_resolution - 1) / 2);
    const auto start = middle - static_cast<std::int32_t>(l.overlap);
    // A multiply by the reciprocal, as the GPU (terrain_vista_compose.slang)
    // gets it.
    const float inv_zone = 1.0F / static_cast<float>(2 * l.overlap);
    const float a = glm::clamp(static_cast<float>(x - start) * inv_zone, 0.0F, 1.0F);
    return a * a * (3.0F - 2.0F * a);
}

glm::ivec2 vista_block_centre(const TerrainParams& params, glm::ivec2 corner) {
    const auto last = static_cast<std::int32_t>(std::max(params.resolution, 3U) - 1);
    return world_texel(params, corner * last);
}

namespace detail {

VistaTexel vista_height(const GradientNoise& noise, const VistaShape& k, const WorldMap& world,
                        glm::ivec2 g) {
    const glm::vec2 gf(static_cast<float>(g.x), static_cast<float>(g.y));
    const glm::vec2 local(gf.x * k.cell_m + k.origin_m, gf.y * k.cell_m + k.origin_m);
    return vista_height_at(noise, k, world, gf, local);
}

VistaTexel vista_height_at(const GradientNoise& noise, const VistaShape& k, const WorldMap& world,
                           glm::vec2 gf, glm::vec2 local) {
    VistaTexel t = vista_detail(noise, k, world_at(k, world, local), gf);
    vista_gullies(k, local, t.height, t.grad);
    return t;
}

VistaTexel vista_detail(const GradientNoise& noise, const VistaShape& k, const WorldSample& w,
                        glm::vec2 gf) {
    // Detail envelope: valley floors stay smooth, ranges carry the full
    // detail, ridge lines a little more (world masks).
    const float altitude = glm::clamp(w.height * k.inv_relief, 0.0F, 1.0F);
    const float envelope = (0.08F + 0.92F * detf::smoothstep(0.02F, 0.45F, altitude)) *
                           (0.55F + 0.45F * w.uplift) * (1.0F + 0.5F * w.ridge);
    const float amp_m = k.detail_m * envelope;

    // iq domain warp of the detail's noise position (its own derivative is
    // left out of the gradient: the warp bends features, it adds no slope).
    const glm::vec2 p(gf.x * k.noise_scale, gf.y * k.noise_scale);
    const glm::vec2 q =
        p + k.warp * glm::vec2(fbm_det(noise, p + glm::vec2(5.2F, 1.3F), 4, k.lacunarity, k.gain),
                               fbm_det(noise, p + glm::vec2(9.7F, 8.3F), 4, k.lacunarity, k.gain));

    // Ridged multifractal (Musgrave, in Ebert et al., "Texturing & Modeling:
    // A Procedural Approach", ch. 16) with derivative damping (Quilez,
    // "Terrain raymarching" / derivative FBM, iquilezles.org): each octave's
    // contribution shrinks with the slope accumulated so far — the world's
    // and the coarser octaves' — so ridges stay sharp and slopes and
    // valleys smooth instead of uniformly rough.
    glm::vec2 slope = w.grad;  // accumulated slope, m/m
    glm::vec2 dgrad(0.0F);     // the detail's own gradient, m/m
    float sum = 0.0F;
    float total = 0.0F;
    float amplitude = 0.5F;
    float frequency = 1.0F;
    float weight = 1.0F;
    for (int o = 0; o < k.octaves; ++o) {
        // Band limit (far-field lattices only; 0 on tiles): an octave
        // shorter than the lattice can resolve would alias.
        if (k.min_wavelength_m > 0.0F && frequency * k.noise_per_m * k.min_wavelength_m > 1.0F) break;
        const NoiseSample n = noise.sample_grad(q * frequency + glm::vec2(1.7F * static_cast<float>(o)));
        const float s = 1.0F - std::abs(n.value);
        const glm::vec2 ds = n.value >= 0.0F ? -n.grad : n.grad;
        // Sharpening narrows the crests of the coarse octaves (arêtes); fine
        // octaves keep the plain ridge, or every texel-scale crest would
        // become a crease.
        const float e = o < 3 ? k.sharpness : 2.0F;
        float ridge = 0.0F;
        float s_e1 = 0.0F;
        detf::pow01_pair(s, e, ridge, s_e1);
        const float dridge = e * s_e1;
        const float r = ridge * weight;
        const float to_slope = weight * amplitude * amp_m * frequency * k.noise_per_m;
        // The damping accumulates the smooth noise's slope, not the ridge's:
        // the ridge derivative flips sign across every crest, and damping
        // from it would jump there and crease the surface along every crest
        // of every octave.
        slope += n.grad * to_slope;
        const float damp = detf::rcp(1.0F + k.damping * glm::dot(slope, slope));
        sum += amplitude * r * damp;
        dgrad += ds * (dridge * to_slope * damp); // this octave's slope, m/m
        total += amplitude;
        weight = glm::clamp(r * 2.0F, 0.0F, 1.0F); // crests spawn finer crests
        frequency *= k.lacunarity;
        amplitude *= k.gain;
    }
    // 0 when the band limit left no octave (a coarse far-field lattice).
    const float inv_total = total > 0.0F ? detf::rcp(total) : 0.0F;
    VistaTexel t;
    t.height = w.height + amp_m * (sum * inv_total - k_ridged_mean);
    t.grad = w.grad + dgrad * inv_total;
    t.drainage = w.drainage;
    return t;
}

glm::vec2 gully_point(glm::vec2 c, std::uint32_t octave, float wavelength) {
    const auto ci = static_cast<std::uint32_t>(static_cast<std::int32_t>(c.x));
    const auto cj = static_cast<std::uint32_t>(static_cast<std::int32_t>(c.y));
    const std::uint32_t h0 = hash_u32(ci * 73856093U ^ cj * 19349663U ^ octave * 83492791U);
    // Scalar lanes, as the GPU twin (terrain_vista_common.slang, #448).
    const float jx = hash_unit(h0);
    const float jz = hash_unit(hash_u32(h0));
    return {(c.x + 0.1F + 0.8F * jx) * wavelength, (c.y + 0.1F + 0.8F * jz) * wavelength};
}

void vista_gullies(const VistaShape& k, glm::vec2 local, float& height, glm::vec2& grad) {
    // Gully filter (Clay John, "Eroded Terrain Noise", Shadertoy 2020;
    // refined by Rune Skovbo Johansen, "Fast and Gorgeous Erosion Filter",
    // 2025): per octave, jittered cell points each carry a cosine whose
    // crests run down the local slope, blended with a smooth kernel, so
    // gullies and spurs follow the fall line. Each octave's gradient steers
    // the next, so finer gullies branch off coarser ones. The amplitude
    // follows the steepness, so flats stay flat.
    for (std::size_t o = 0; o < vista_gully_octaves && k.gullies > 0.0F; ++o) {
        // Scalar lanes throughout, as the GPU twin (terrain_vista_common.slang:
        // Metal has dropped a lane of this filter's float2 arithmetic, #448);
        // per lane the operations are those of the vector form.
        const float gx = grad.x;
        const float gz = grad.y;
        const float len2 = gx * gx + gz * gz;
        if (len2 < 1e-8F) break;
        const float inv_len = detf::rsqrt(len2);
        const float across_x = -(gz * inv_len);
        const float across_z = gx * inv_len;
        if (k.gully_wavelength_m[o] < k.min_wavelength_m) break; // band limit (far field)
        const float inv_l = k.gully_inv_wavelength[o];
        const float cell_x = std::floor(local.x * inv_l);
        const float cell_z = std::floor(local.y * inv_l);
        float v = 0.0F;
        float dv_x = 0.0F;
        float dv_z = 0.0F;
        float wsum = 0.0F;
        for (std::int32_t j = -1; j <= 1; ++j) {
            for (std::int32_t i = -1; i <= 1; ++i) {
                const glm::vec2 c(cell_x + static_cast<float>(i), cell_z + static_cast<float>(j));
                const glm::vec2 point =
                    gully_point(c, static_cast<std::uint32_t>(o), k.gully_wavelength_m[o]);
                const float off_x = (local.x - point.x) * inv_l; // in wavelengths
                const float off_z = (local.y - point.y) * inv_l;
                const float d2 = off_x * off_x + off_z * off_z;
                // Radius one wavelength: a point outside the 3x3 cells is
                // at least 1.1 wavelengths away (jitter keeps points 0.1
                // from their cell's sides), so none is ever cut off. A point
                // at d2 >= 1 has weight exactly 0, and adding its +-0 terms
                // changes no bit: skip its sincos (the GPU does the same).
                if (d2 >= 1.0F) continue;
                const float fall = glm::max(0.0F, 1.0F - d2);
                const float wgt = fall * fall;
                const float phase = (off_x * across_x + off_z * across_z) * k_two_pi;
                float sin_phase = 0.0F;
                float cos_phase = 0.0F;
                detf::sincos(phase, sin_phase, cos_phase);
                v += wgt * cos_phase;
                const float s = wgt * -sin_phase * k_two_pi * inv_l;
                dv_x += s * across_x;
                dv_z += s * across_z;
                wsum += wgt;
            }
        }
        if (wsum <= 0.0F) continue;
        const float inv_w = detf::rcp(wsum);
        const float steep = detf::smoothstep(0.08F, 0.6F, len2 * inv_len);
        const float a = k.gullies * 0.12F * k.gully_wavelength_m[o] * steep;
        height += a * v * inv_w;
        const float g = a * inv_w;
        grad = glm::vec2(gx + g * dv_x, gz + g * dv_z);
    }
}

} // namespace detail

} // namespace engine::terrain
