// Biome placement, the CPU reference — see include/engine/scene/biome_place.hpp.
// assets/shaders/lib/biome_common.slang (R14.4 PR 2) mirrors it; keep them in
// step.

#include "engine/scene/biome_place.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "engine/scene/scatter_domains.hpp"
#include "engine/terrain/heightmap.hpp"
#include "scatter_random.hpp"
#include "terrain/det_float.hpp"

namespace engine::scene {

namespace {

using scatter_detail::cos_deg;
using scatter_detail::yaw_quat;

constexpr float k_max_cell_m = 10000.0F;
// Salts that keep the hash streams of one cell apart.
constexpr std::uint32_t k_salt_candidate = 0x9E3779B9U;
constexpr std::uint32_t k_salt_cluster = 0x7F4A7C15U;

using terrain::detf::rcp;
using terrain::detf::rsqrt;

// scatter_detail::tilt_from_y with the normalisation as rsqrt: the shortest
// arc taking +Y to the unit vector `up`.
glm::quat tilt_from_y(const glm::vec3& up) {
    const float w = 1.0F + up.y;
    if (w < 1e-6F) return {0.0F, 1.0F, 0.0F, 0.0F}; // u = -Y: half turn about X
    const float x = up.z;
    const float z = -up.x;
    const float inv = rsqrt(w * w + x * x + z * z);
    return {w * inv, x * inv, 0.0F, z * inv};
}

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

// Weight of value `v` under a range rule (min, max, soft) that is on.
float range_weight(glm::vec4 r, float v) {
    const float min = r.x;
    const float max = r.y;
    const float soft = r.z;
    if (v < min) return soft > 0.0F ? smoothstep01((v - (min - soft)) * rcp(soft)) : 0.0F;
    if (v > max) return soft > 0.0F ? 1.0F - smoothstep01((v - max) * rcp(soft)) : 0.0F;
    return 1.0F;
}

// The slope rule in cosine space (no acos): an angle in [min, max] is a
// cosine in [cos max, cos min]; the soft bands map through the cosine too.
// `c` = (cos min, cos max, cos(min - soft), cos(max + soft)).
float slope_weight(glm::vec4 c, float soft, float cos_slope) {
    const float c_min = c.x; // the shallow end (larger cosine)
    const float c_max = c.y;
    if (cos_slope > c_min) { // shallower than min (unreachable when min is 0)
        if (!(soft > 0.0F)) return 0.0F;
        return 1.0F - smoothstep01((cos_slope - c_min) * rcp(std::max(c.z - c_min, 1e-6F)));
    }
    if (cos_slope < c_max) {
        if (!(soft > 0.0F)) return 0.0F;
        return 1.0F - smoothstep01((c_max - cos_slope) * rcp(std::max(c_max - c.w, 1e-6F)));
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
    const glm::vec2 p = xz * rcp(scale);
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
    // Heightmap::normal's central differences, normalised with rsqrt.
    const float step = map.metres_per_texel();
    const float hl = map.sample(local.x - step, local.y);
    const float hr = map.sample(local.x + step, local.y);
    const float hd = map.sample(local.x, local.y - step);
    const float hu = map.sample(local.x, local.y + step);
    const glm::vec3 n(hl - hr, 2.0F * step, hd - hu);
    g.normal = n * rsqrt((n.x * n.x + n.y * n.y) + n.z * n.z);
    if (map.fields.valid() && map.fields.resolution == map.resolution) {
        const float inv = 1.0F / map.metres_per_texel();
        const float top = static_cast<float>(map.resolution - 1);
        g.fields = sample_fields(map.fields, std::clamp(local.x * inv, 0.0F, top),
                                 std::clamp(local.y * inv, 0.0F, top));
        g.has_fields = true;
    }
    return g;
}

BiomeRecipeConstants biome_recipe_constants(const BiomeRecipe& r, std::uint32_t index) {
    using C = BiomeRecipeConstants;
    C c;
    c.key = biome_recipe_key(r, index);
    c.cell = biome_cell_size(r);
    c.margin = std::min(std::max(r.min_spacing, 0.0F), c.cell) * 0.5F;
    c.span = c.cell - 2.0F * c.margin;
    c.priority = r.priority;
    c.clearance = biome_clearance(r);
    const auto flag = [&](bool on, std::uint32_t bit) { c.flags |= on ? bit : 0U; };
    // Soft bands and falloffs divide (as rcp, which needs a normal float):
    // anything below FLT_MIN-ish is a hard edge.
    const auto band = [](float v) { return v > 1e-30F ? v : 0.0F; };
    flag(r.enabled && r.density > 0.0F, C::placeable);
    flag(r.height.enabled, C::height);
    flag(r.slope.enabled, C::slope);
    flag(r.aspect.enabled, C::aspect);
    flag(r.tree_line.enabled, C::tree_line);
    flag(r.flow.enabled, C::flow);
    flag(r.deposition.enabled, C::deposition);
    flag(r.wear.enabled, C::wear);
    flag(r.curvature.enabled, C::curvature);
    flag(r.cluster.strength > 0.0F && r.cluster.scale_m > 1e-30F, C::cluster);
    flag(r.random_yaw, C::random_yaw);
    c.cluster_scale = r.cluster.scale_m;
    c.height_range = {r.height.min, r.height.max, band(r.height.soft), std::clamp(r.cluster.strength, 0.0F, 1.0F)};
    c.slope_cos = {cos_deg(r.slope.min), cos_deg(r.slope.max), cos_deg(std::max(r.slope.min - r.slope.soft, 0.0F)),
                   cos_deg(std::min(r.slope.max + r.slope.soft, 90.0F))};
    const glm::vec2 facing = bearing(r.aspect.facing_deg);
    c.aspect_rule = {facing.x, facing.y, r.aspect.min_alignment, band(r.aspect.soft)};
    c.tree_line_rule = {cos_deg(r.aspect.flat_deg), r.tree_line.altitude_m, band(r.tree_line.falloff_m),
                        r.tree_line.aspect_shift_m};
    const glm::vec2 warm = bearing(r.tree_line.warm_deg);
    c.warm_scale = {warm.x, warm.y, r.scale_range.x, r.scale_range.y};
    c.look = {std::clamp(r.align_to_normal, 0.0F, 1.0F), r.base_offset, band(r.slope.soft), 0.0F};
    const auto range = [&](const BiomeRange& f) { return glm::vec4(f.min, f.max, band(f.soft), 0.0F); };
    c.fields = {range(r.flow), range(r.deposition), range(r.wear), range(r.curvature)};
    return c;
}

float biome_weight(const BiomeRecipeConstants& r, std::uint32_t seed, glm::vec2 xz, const BiomeGroundSample& g) {
    using C = BiomeRecipeConstants;
    float w = (r.flags & C::height) != 0U ? range_weight(r.height_range, g.height) : 1.0F;
    if (!(w > 0.0F)) return 0.0F;
    const float cos_slope = std::clamp(g.normal.y, -1.0F, 1.0F);
    if ((r.flags & C::slope) != 0U) w *= slope_weight(r.slope_cos, r.look.z, cos_slope);
    // The downhill direction on XZ (the normal leans downhill).
    const glm::vec2 lean(g.normal.x, g.normal.z);
    const float lean2 = lean.x * lean.x + lean.y * lean.y;
    const glm::vec2 downhill = lean2 > 1e-12F ? lean * rsqrt(lean2) : glm::vec2(0.0F);
    if ((r.flags & C::aspect) != 0U && cos_slope < r.tree_line_rule.x) {
        const float align = downhill.x * r.aspect_rule.x + downhill.y * r.aspect_rule.y;
        const float min_alignment = r.aspect_rule.z;
        const float soft = r.aspect_rule.w;
        if (align < min_alignment) {
            w *= soft > 0.0F ? smoothstep01((align - (min_alignment - soft)) * rcp(soft)) : 0.0F;
        }
    }
    if ((r.flags & C::tree_line) != 0U) {
        const float sin2 = 1.0F - cos_slope * cos_slope;
        const float sin_slope = sin2 > 1e-30F ? sin2 * rsqrt(sin2) : 0.0F;
        const float facing_warm = downhill.x * r.warm_scale.x + downhill.y * r.warm_scale.y;
        const float line = r.tree_line_rule.y + r.tree_line_rule.w * facing_warm * sin_slope;
        if (g.height >= line) return 0.0F;
        const float falloff = r.tree_line_rule.z;
        if (falloff > 0.0F) w *= 1.0F - smoothstep01((g.height - (line - falloff)) * rcp(falloff));
    }
    if (g.has_fields) {
        if ((r.flags & C::flow) != 0U) w *= range_weight(r.fields[0], g.fields.x);
        if ((r.flags & C::deposition) != 0U) w *= range_weight(r.fields[1], g.fields.y);
        if ((r.flags & C::wear) != 0U) w *= range_weight(r.fields[2], g.fields.z);
        if ((r.flags & C::curvature) != 0U) w *= range_weight(r.fields[3], g.fields.w);
    }
    if ((r.flags & C::cluster) != 0U) {
        const float s = r.height_range.w;
        w *= 1.0F - s + s * cluster_noise(seed, r.key, r.cluster_scale, xz);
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

// floor(v / cell), the division as rcp (the shader's biome_cell_index).
std::int32_t cell_index(float v, float cell) { return static_cast<std::int32_t>(std::floor(v * rcp(cell))); }

struct Candidate {
    glm::vec2  xz{0.0F};
    glm::uvec4 hash{0U};
};

Candidate candidate(std::uint32_t seed, const BiomeRecipeConstants& l, std::int32_t ix, std::int32_t iz) {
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
Contest contest(std::uint32_t seed, std::span<const BiomeRecipeConstants> recipes, std::uint32_t index,
                glm::vec2 xz, const BiomeGround& tile, std::span<const BiomeGround> world) {
    const BiomeRecipeConstants& self = recipes[index];
    bool pending = false;
    for (std::uint32_t j = 0; j < recipes.size(); ++j) {
        const BiomeRecipeConstants& other = recipes[j];
        if (j == index || other.priority <= self.priority) continue;
        const float radius = other.clearance;
        if (!(radius > 0.0F)) continue;
        const std::int32_t x0 = cell_index(xz.x - radius, other.cell);
        const std::int32_t x1 = cell_index(xz.x + radius, other.cell);
        const std::int32_t z0 = cell_index(xz.y - radius, other.cell);
        const std::int32_t z1 = cell_index(xz.y + radius, other.cell);
        for (std::int32_t iz = z0; iz <= z1; ++iz) {
            for (std::int32_t ix = x0; ix <= x1; ++ix) {
                const Candidate c = candidate(seed, other, ix, iz);
                const glm::vec2 d = c.xz - xz;
                if (!(d.x * d.x + d.y * d.y < radius * radius)) continue;
                const BiomeGround* g = owner(c.xz, tile, world);
                if (g == nullptr) {
                    pending = true;
                    continue;
                }
                const float w = biome_weight(other, seed, c.xz, biome_sample_ground(*g, c.xz));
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
    std::vector<BiomeRecipeConstants> recipes;
    recipes.reserve(biome.recipes.size());
    for (std::uint32_t i = 0; i < biome.recipes.size(); ++i) {
        recipes.push_back(biome_recipe_constants(biome.recipes[i], i));
    }
    const BiomeRecipeConstants& r = recipes[index];
    const BiomeRect area = tile_clip(tile, clip);
    const glm::vec2 lo = area.min;
    const glm::vec2 hi = area.max;
    if (!(lo.x < hi.x) || !(lo.y < hi.y)) return stats;
    const std::int32_t x0 = cell_index(lo.x, r.cell);
    const std::int32_t x1 = cell_index(hi.x, r.cell);
    const std::int32_t z0 = cell_index(lo.y, r.cell);
    const std::int32_t z1 = cell_index(hi.y, r.cell);
    for (std::int32_t iz = z0; iz <= z1; ++iz) {
        for (std::int32_t ix = x0; ix <= x1; ++ix) {
            const Candidate c = candidate(biome.seed, r, ix, iz);
            const glm::vec2 xz = c.xz;
            // Half-open: each candidate belongs to exactly one tile (and
            // one clip rectangle of a partition).
            if (xz.x < lo.x || xz.x >= hi.x || xz.y < lo.y || xz.y >= hi.y) continue;
            ++stats.candidates;
            const BiomeGroundSample g = biome_sample_ground(tile, xz);
            const float w = biome_weight(r, biome.seed, xz, g);
            if (!(unit(c.hash.z) < w)) continue;
            switch (contest(biome.seed, recipes, index, xz, tile, world)) {
            case Contest::beaten: ++stats.suppressed; continue;
            case Contest::pending: ++stats.pending; continue;
            case Contest::clear: break;
            }
            out.push_back(biome_placement(r, index, c.hash, glm::vec3(xz.x, g.height, xz.y), g.normal));
            ++stats.kept;
        }
    }
    return stats;
}

BiomePlacement biome_placement(const BiomeRecipeConstants& r, std::uint32_t index, glm::uvec4 hash,
                               glm::vec3 ground, glm::vec3 normal) {
    // The look: three more draws from a second round of the hash.
    const glm::uvec4 d = biome_pcg4d(hash);
    BiomePlacement p;
    p.recipe = index;
    p.scale = r.warm_scale.z + (r.warm_scale.w - r.warm_scale.z) * unit(d.x);
    const float a = r.look.x;
    const glm::vec3 v = glm::vec3(0.0F, 1.0F, 0.0F) + (normal - glm::vec3(0.0F, 1.0F, 0.0F)) * a;
    const float l2 = (v.x * v.x + v.y * v.y) + v.z * v.z;
    const glm::vec3 up = l2 > 1e-12F ? v * rsqrt(l2) : glm::vec3(0.0F, 1.0F, 0.0F);
    const glm::quat yaw = (r.flags & BiomeRecipeConstants::random_yaw) != 0U ? yaw_quat(unit(d.y))
                                                                            : glm::quat(1.0F, 0.0F, 0.0F, 0.0F);
    p.rotation = tilt_from_y(up) * yaw;
    p.position = ground + up * (r.look.y * p.scale);
    return p;
}

} // namespace engine::scene
