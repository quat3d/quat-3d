// Biome placement, the CPU reference — see include/engine/scene/biome_place.hpp.
// assets/shaders/lib/biome_place.slang (R14.4 PR 2) mirrors it; keep them in
// step.

#include "engine/scene/biome_place.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "engine/scene/scatter_domains.hpp"
#include "engine/terrain/heightmap.hpp"
#include "scatter_random.hpp"

namespace engine::scene {

namespace {

using scatter_detail::cos_deg;
using scatter_detail::tilt_from_y;
using scatter_detail::yaw_quat;

constexpr float k_max_cell_m = 10000.0F;
// Salts that keep the hash streams of one cell apart.
constexpr std::uint32_t k_salt_candidate = 0x9E3779B9U;
constexpr std::uint32_t k_salt_cluster = 0x7F4A7C15U;

// [0, 1) from the top 24 bits of a hash word (exact in a float).
float unit(std::uint32_t bits) {
    return static_cast<float>(bits >> 8U) * (1.0F / 16777216.0F);
}

std::uint32_t bits_of(std::int32_t v) {
    std::uint32_t u = 0;
    std::memcpy(&u, &v, sizeof u);
    return u;
}

float smoothstep01(float t) {
    t = std::clamp(t, 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

// Weight of value `v` under a range rule.
float range_weight(const BiomeRange& r, float v) {
    if (!r.enabled) return 1.0F;
    if (v < r.min) return r.soft > 0.0F ? smoothstep01((v - (r.min - r.soft)) / r.soft) : 0.0F;
    if (v > r.max) return r.soft > 0.0F ? 1.0F - smoothstep01((v - r.max) / r.soft) : 0.0F;
    return 1.0F;
}

// The slope rule in cosine space (no acos): an angle in [min, max] is a
// cosine in [cos max, cos min]; the soft bands map through the cosine too.
float slope_weight(const BiomeRange& r, float cos_slope) {
    if (!r.enabled) return 1.0F;
    const float lo = std::max(r.min - r.soft, 0.0F);
    const float hi = std::min(r.max + r.soft, 90.0F);
    const float c_min = cos_deg(r.min); // the shallow end (larger cosine)
    const float c_max = cos_deg(r.max);
    if (cos_slope > c_min) { // shallower than min (unreachable when min is 0)
        if (!(r.soft > 0.0F)) return 0.0F;
        const float c_lo = cos_deg(lo);
        return 1.0F - smoothstep01((cos_slope - c_min) / std::max(c_lo - c_min, 1e-6F));
    }
    if (cos_slope < c_max) {
        if (!(r.soft > 0.0F)) return 0.0F;
        const float c_hi = cos_deg(hi);
        return 1.0F - smoothstep01((c_max - cos_slope) / std::max(c_max - c_hi, 1e-6F));
    }
    return 1.0F;
}

// (sin, cos) of a compass bearing: 0 = +Z, 90 = +X.
glm::vec2 bearing(float deg) {
    const glm::vec2 sc = turn_sincos(deg * (1.0F / 360.0F));
    return {sc.x, sc.y}; // x = sin (toward +X), y = cos (toward +Z)
}

// Smooth value noise in [0, 1] of feature size `scale` at `xz`.
float cluster_noise(std::uint32_t seed, std::uint32_t key, float scale, glm::vec2 xz) {
    const glm::vec2 p = xz / scale;
    const float fx = std::floor(p.x);
    const float fz = std::floor(p.y);
    const auto ix = static_cast<std::int32_t>(fx);
    const auto iz = static_cast<std::int32_t>(fz);
    const auto corner = [&](std::int32_t dx, std::int32_t dz) {
        return unit(biome_pcg4d({seed, key ^ k_salt_cluster, bits_of(ix + dx), bits_of(iz + dz)}).x);
    };
    const float tx = smoothstep01(p.x - fx);
    const float tz = smoothstep01(p.y - fz);
    const float a = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * tx;
    const float b = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * tx;
    return a + (b - a) * tz;
}

// Bilinear field sample at texel coordinates (fx, fz).
glm::vec4 sample_fields(const terrain::TerrainFields& f, float fx, float fz) {
    const auto x0 = static_cast<std::int32_t>(std::floor(fx));
    const auto z0 = static_cast<std::int32_t>(std::floor(fz));
    const float tx = fx - static_cast<float>(x0);
    const float tz = fz - static_cast<float>(z0);
    const glm::vec4 a = f.at(x0, z0) + (f.at(x0 + 1, z0) - f.at(x0, z0)) * tx;
    const glm::vec4 b = f.at(x0, z0 + 1) + (f.at(x0 + 1, z0 + 1) - f.at(x0, z0 + 1)) * tx;
    return a + (b - a) * tz;
}

} // namespace

glm::uvec4 biome_pcg4d(glm::uvec4 v) {
    v = v * 1664525U + 1013904223U;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    v = v ^ (v >> 16U);
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    return v;
}

std::uint32_t biome_recipe_key(const BiomeRecipe& recipe, std::uint32_t index) {
    if (recipe.name.empty()) return index;
    std::uint32_t h = 2166136261U; // FNV-1a
    for (const char c : recipe.name) {
        h ^= static_cast<unsigned char>(c);
        h *= 16777619U;
    }
    return h;
}

float biome_cell_size(const BiomeRecipe& recipe) {
    if (!(recipe.density > 0.0F)) return k_max_cell_m;
    return std::min(1.0F / std::sqrt(recipe.density), k_max_cell_m);
}

BiomeGroundSample biome_sample_ground(const BiomeGround& tile, glm::vec2 xz) {
    BiomeGroundSample g;
    const terrain::Heightmap& map = *tile.map;
    const glm::vec2 local = xz - glm::vec2(tile.origin.x, tile.origin.z);
    g.height = tile.origin.y + map.sample(local.x, local.y);
    g.normal = map.normal(local.x, local.y);
    if (map.fields.valid() && map.fields.resolution == map.resolution) {
        const float inv = 1.0F / map.metres_per_texel();
        const float top = static_cast<float>(map.resolution - 1);
        g.fields = sample_fields(map.fields, std::clamp(local.x * inv, 0.0F, top),
                                 std::clamp(local.y * inv, 0.0F, top));
        g.has_fields = true;
    }
    return g;
}

float biome_weight(const BiomeRecipe& r, std::uint32_t seed, std::uint32_t key, glm::vec2 xz,
                   const BiomeGroundSample& g) {
    float w = range_weight(r.height, g.height);
    if (!(w > 0.0F)) return 0.0F;
    const float cos_slope = std::clamp(g.normal.y, -1.0F, 1.0F);
    w *= slope_weight(r.slope, cos_slope);
    // The downhill direction on XZ (the normal leans downhill).
    const glm::vec2 lean(g.normal.x, g.normal.z);
    const float lean_len = std::sqrt(glm::dot(lean, lean));
    const glm::vec2 downhill = lean_len > 1e-6F ? lean / lean_len : glm::vec2(0.0F);
    if (r.aspect.enabled && cos_slope < cos_deg(r.aspect.flat_deg)) {
        const glm::vec2 f = bearing(r.aspect.facing_deg);
        const float align = glm::dot(downhill, f);
        if (align < r.aspect.min_alignment) {
            w *= r.aspect.soft > 0.0F
                     ? smoothstep01((align - (r.aspect.min_alignment - r.aspect.soft)) / r.aspect.soft)
                     : 0.0F;
        }
    }
    if (r.tree_line.enabled) {
        const glm::vec2 warm = bearing(r.tree_line.warm_deg);
        const float sin_slope = std::sqrt(std::max(1.0F - cos_slope * cos_slope, 0.0F));
        const float line =
            r.tree_line.altitude_m + r.tree_line.aspect_shift_m * glm::dot(downhill, warm) * sin_slope;
        if (g.height >= line) return 0.0F;
        if (r.tree_line.falloff_m > 0.0F) {
            w *= 1.0F - smoothstep01((g.height - (line - r.tree_line.falloff_m)) / r.tree_line.falloff_m);
        }
    }
    if (g.has_fields) {
        w *= range_weight(r.flow, g.fields.x);
        w *= range_weight(r.deposition, g.fields.y);
        w *= range_weight(r.wear, g.fields.z);
        w *= range_weight(r.curvature, g.fields.w);
    }
    if (r.cluster.strength > 0.0F && r.cluster.scale_m > 0.0F) {
        const float s = std::clamp(r.cluster.strength, 0.0F, 1.0F);
        w *= 1.0F - s + s * cluster_noise(seed, key, r.cluster.scale_m, xz);
    }
    return std::clamp(w, 0.0F, 1.0F);
}

namespace {

// The part of `tile` inside `clip` (empty when max <= min on an axis).
BiomeRect tile_clip(const BiomeGround& tile, const BiomeRect& clip) {
    const glm::vec2 lo(tile.origin.x, tile.origin.z);
    return {glm::max(lo, clip.min), glm::min(lo + glm::vec2(tile.map->tile_size_m), clip.max)};
}

bool placeable(const BiomeRecipe& r) { return r.enabled && r.density > 0.0F; }

bool placeable(const Biome& biome, std::uint32_t index, const BiomeGround& tile) {
    return index < biome.recipes.size() && tile.map != nullptr && tile.map->valid() &&
           placeable(biome.recipes[index]);
}

// A recipe's candidate lattice.
struct Lattice {
    std::uint32_t key = 0;
    float         cell = 1.0F;
    float         margin = 0.0F;
    float         span = 1.0F;
};

Lattice lattice_of(const BiomeRecipe& r, std::uint32_t index) {
    Lattice l;
    l.key = biome_recipe_key(r, index);
    l.cell = biome_cell_size(r);
    l.margin = std::min(std::max(r.min_spacing, 0.0F), l.cell) * 0.5F;
    l.span = l.cell - 2.0F * l.margin;
    return l;
}

std::int32_t cell_index(float v, float cell) { return static_cast<std::int32_t>(std::floor(v / cell)); }

struct Candidate {
    glm::vec2  xz{0.0F};
    glm::uvec4 hash{0U};
};

Candidate candidate(std::uint32_t seed, const Lattice& l, std::int32_t ix, std::int32_t iz) {
    Candidate c;
    c.hash = biome_pcg4d({seed, l.key ^ k_salt_candidate, bits_of(ix), bits_of(iz)});
    c.xz = glm::vec2(static_cast<float>(ix) * l.cell + l.margin + l.span * unit(c.hash.x),
                     static_cast<float>(iz) * l.cell + l.margin + l.span * unit(c.hash.y));
    return c;
}

bool holds(const BiomeGround& g, glm::vec2 xz) {
    if (g.map == nullptr || !g.map->valid()) return false;
    const glm::vec2 lo(g.origin.x, g.origin.z);
    const glm::vec2 hi = lo + glm::vec2(g.map->tile_size_m);
    return xz.x >= lo.x && xz.x < hi.x && xz.y >= lo.y && xz.y < hi.y;
}

// The resident tile that owns `xz` (half-open), or nullptr.
const BiomeGround* owner(glm::vec2 xz, const BiomeGround& tile, std::span<const BiomeGround> world) {
    if (holds(tile, xz)) return &tile;
    for (const BiomeGround& g : world) {
        if (holds(g, xz)) return &g;
    }
    return nullptr;
}

enum class Contest : std::uint8_t { clear, beaten, pending };

// Whether a candidate of recipe `index` at `xz` stands within the clearance
// of a higher-priority candidate that its own rules keep. A beaten verdict
// found on resident ground is final whatever else is missing; otherwise a
// competitor on a missing tile leaves the candidate pending.
Contest contest(const Biome& biome, std::uint32_t index, glm::vec2 xz, const BiomeGround& tile,
                std::span<const BiomeGround> world) {
    const BiomeRecipe& self = biome.recipes[index];
    bool pending = false;
    for (std::uint32_t j = 0; j < biome.recipes.size(); ++j) {
        const BiomeRecipe& other = biome.recipes[j];
        if (j == index || other.priority <= self.priority) continue;
        const float radius = biome_clearance(other);
        if (!(radius > 0.0F)) continue;
        const Lattice l = lattice_of(other, j);
        const std::int32_t x0 = cell_index(xz.x - radius, l.cell);
        const std::int32_t x1 = cell_index(xz.x + radius, l.cell);
        const std::int32_t z0 = cell_index(xz.y - radius, l.cell);
        const std::int32_t z1 = cell_index(xz.y + radius, l.cell);
        for (std::int32_t iz = z0; iz <= z1; ++iz) {
            for (std::int32_t ix = x0; ix <= x1; ++ix) {
                const Candidate c = candidate(biome.seed, l, ix, iz);
                const glm::vec2 d = c.xz - xz;
                if (!(d.x * d.x + d.y * d.y < radius * radius)) continue;
                const BiomeGround* g = owner(c.xz, tile, world);
                if (g == nullptr) {
                    pending = true;
                    continue;
                }
                const float w = biome_weight(other, biome.seed, l.key, c.xz, biome_sample_ground(*g, c.xz));
                if (unit(c.hash.z) < w) return Contest::beaten;
            }
        }
    }
    return pending ? Contest::pending : Contest::clear;
}

} // namespace

float biome_clearance(const BiomeRecipe& recipe) {
    if (!placeable(recipe) || !(recipe.clearance_m > 0.0F)) return 0.0F;
    return std::min(recipe.clearance_m, k_biome_clearance_cells * biome_cell_size(recipe));
}

std::uint32_t biome_contest_cells(const Biome& biome, std::uint32_t index) {
    if (index >= biome.recipes.size()) return 0;
    std::uint32_t cells = 0;
    for (std::uint32_t j = 0; j < biome.recipes.size(); ++j) {
        const BiomeRecipe& other = biome.recipes[j];
        if (j == index || other.priority <= biome.recipes[index].priority) continue;
        const float radius = biome_clearance(other);
        if (!(radius > 0.0F)) continue;
        const auto side = static_cast<std::uint32_t>(std::ceil(2.0F * radius / biome_cell_size(other))) + 1U;
        cells += side * side;
    }
    return cells;
}

double biome_candidate_estimate(const Biome& biome, std::uint32_t index, const BiomeGround& tile,
                                const BiomeRect& clip) {
    if (!placeable(biome, index, tile)) return 0.0;
    const BiomeRect area = tile_clip(tile, clip);
    const glm::vec2 size = area.max - area.min;
    if (!(size.x > 0.0F) || !(size.y > 0.0F)) return 0.0;
    // The loop visits floor(hi / c) - floor(lo / c) + 1 <= size / c + 2
    // cells per axis: an upper bound, also for a sliver narrower than a cell.
    const double cell = biome_cell_size(biome.recipes[index]);
    return (static_cast<double>(size.x) / cell + 2.0) * (static_cast<double>(size.y) / cell + 2.0);
}

BiomeTileStats biome_place_tile(const Biome& biome, std::uint32_t index, const BiomeGround& tile,
                                std::vector<BiomePlacement>& out, const BiomeRect& clip,
                                std::span<const BiomeGround> world) {
    BiomeTileStats stats;
    if (!placeable(biome, index, tile)) return stats;
    const BiomeRecipe& r = biome.recipes[index];
    const Lattice l = lattice_of(r, index);
    const BiomeRect area = tile_clip(tile, clip);
    const glm::vec2 lo = area.min;
    const glm::vec2 hi = area.max;
    if (!(lo.x < hi.x) || !(lo.y < hi.y)) return stats;
    const std::int32_t x0 = cell_index(lo.x, l.cell);
    const std::int32_t x1 = cell_index(hi.x, l.cell);
    const std::int32_t z0 = cell_index(lo.y, l.cell);
    const std::int32_t z1 = cell_index(hi.y, l.cell);
    for (std::int32_t iz = z0; iz <= z1; ++iz) {
        for (std::int32_t ix = x0; ix <= x1; ++ix) {
            const Candidate c = candidate(biome.seed, l, ix, iz);
            const glm::vec2 xz = c.xz;
            // Half-open: each candidate belongs to exactly one tile (and
            // one clip rectangle of a partition).
            if (xz.x < lo.x || xz.x >= hi.x || xz.y < lo.y || xz.y >= hi.y) continue;
            ++stats.candidates;
            const BiomeGroundSample g = biome_sample_ground(tile, xz);
            const float w = biome_weight(r, biome.seed, l.key, xz, g);
            if (!(unit(c.hash.z) < w)) continue;
            switch (contest(biome, index, xz, tile, world)) {
            case Contest::beaten: ++stats.suppressed; continue;
            case Contest::pending: ++stats.pending; continue;
            case Contest::clear: break;
            }
            // The look: three more draws from a second round of the hash.
            const glm::uvec4 d = biome_pcg4d(c.hash);
            BiomePlacement p;
            p.recipe = index;
            p.scale = r.scale_range.x + (r.scale_range.y - r.scale_range.x) * unit(d.x);
            const float a = std::clamp(r.align_to_normal, 0.0F, 1.0F);
            const glm::vec3 up = scatter_detail::unit_or(
                glm::vec3(0.0F, 1.0F, 0.0F) + (g.normal - glm::vec3(0.0F, 1.0F, 0.0F)) * a,
                glm::vec3(0.0F, 1.0F, 0.0F));
            const glm::quat yaw = r.random_yaw ? yaw_quat(unit(d.y)) : glm::quat(1.0F, 0.0F, 0.0F, 0.0F);
            p.rotation = tilt_from_y(up) * yaw;
            p.position = glm::vec3(xz.x, g.height, xz.y) + up * (r.base_offset * p.scale);
            out.push_back(p);
            ++stats.kept;
        }
    }
    return stats;
}

} // namespace engine::scene
