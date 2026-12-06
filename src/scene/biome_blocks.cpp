// Biome placement blocks — see include/engine/scene/biome_blocks.hpp.

#include "engine/scene/biome_blocks.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

#include "engine/scene/biome_place.hpp"

namespace engine::scene {

namespace {

std::uint64_t mix(std::uint64_t h, std::uint64_t v) {
    // FNV-1a over the 8 bytes of v.
    for (int i = 0; i < 8; ++i) {
        h ^= (v >> (8 * i)) & 0xFFU;
        h *= 1099511628211ULL;
    }
    return h;
}

std::uint64_t bits(float v) {
    std::uint32_t u = 0;
    std::memcpy(&u, &v, sizeof u);
    return u;
}

bool placeable(const BiomeRecipe& r) { return r.enabled && r.density > 0.0F && r.range_m > 0.0F; }

// Admission order: in range, nearer, higher priority, recipe, z, x.
bool before(const BiomeJob& a, const BiomeJob& b, const Biome& biome) {
    if (a.in_range != b.in_range) return a.in_range;
    if (a.distance != b.distance) return a.distance < b.distance;
    const std::int32_t pa = biome.recipes[a.key.recipe].priority;
    const std::int32_t pb = biome.recipes[b.key.recipe].priority;
    if (pa != pb) return pa > pb;
    return a.key < b.key;
}

} // namespace

glm::vec2 biome_block_min(glm::ivec2 block) { return glm::vec2(block) * k_biome_block_m; }

float biome_block_distance(glm::ivec2 block, glm::vec2 point) {
    const glm::vec2 lo = biome_block_min(block);
    const glm::vec2 nearest = glm::clamp(point, lo, lo + glm::vec2(k_biome_block_m));
    const glm::vec2 d = point - nearest;
    return std::sqrt(d.x * d.x + d.y * d.y);
}

std::uint64_t biome_tiles_signature(std::span<const BiomeTileRef> tiles, glm::vec2 lo, glm::vec2 hi) {
    // Order-independent: the tiles may arrive in any order.
    std::vector<std::uint64_t> each;
    for (const BiomeTileRef& t : tiles) {
        const glm::vec2 tlo = t.origin_xz;
        const glm::vec2 thi = t.origin_xz + glm::vec2(t.size_m);
        if (thi.x <= lo.x || thi.y <= lo.y || tlo.x >= hi.x || tlo.y >= hi.y) continue;
        std::uint64_t h = 1469598103934665603ULL;
        h = mix(h, bits(t.origin_xz.x));
        h = mix(h, bits(t.origin_xz.y));
        h = mix(h, bits(t.size_m));
        h = mix(h, t.revision);
        each.push_back(h);
    }
    std::ranges::sort(each);
    std::uint64_t h = 1469598103934665603ULL;
    for (const std::uint64_t v : each) h = mix(h, v);
    return mix(h, each.size());
}

float biome_reach(const Biome& biome) {
    float reach = 0.0F;
    for (const BiomeRecipe& r : biome.recipes) reach = std::max(reach, biome_clearance(r));
    return reach;
}

bool BiomeBlockPlanner::update(const Biome& biome, std::uint64_t generation, glm::vec2 camera_xz,
                               std::span<const BiomeTileRef> tiles, std::span<const std::uint32_t> recipe_parts) {
    const bool regenerate = !has_generation_ || generation != generation_;
    generation_ = generation;
    has_generation_ = true;

    // Residency: keep jobs within range + hysteresis, add those in range.
    std::map<BiomeJobKey, BiomeJob> next;
    for (BiomeJob& j : jobs_) {
        if (j.key.recipe >= biome.recipes.size() || !placeable(biome.recipes[j.key.recipe])) continue;
        const BiomeRecipe& r = biome.recipes[j.key.recipe];
        j.distance = biome_block_distance(j.key.block, camera_xz);
        if (!(j.distance < r.range_m + k_biome_block_hysteresis_m)) continue;
        if (regenerate) j.count.reset();
        next.emplace(j.key, j);
    }
    for (std::uint32_t i = 0; i < biome.recipes.size(); ++i) {
        const BiomeRecipe& r = biome.recipes[i];
        if (!placeable(r)) continue;
        const float range = std::min(r.range_m, k_max_biome_range_m);
        const auto lo = glm::ivec2(glm::floor((camera_xz - range) / k_biome_block_m));
        const auto hi = glm::ivec2(glm::floor((camera_xz + range) / k_biome_block_m));
        for (int bz = lo.y; bz <= hi.y; ++bz) {
            for (int bx = lo.x; bx <= hi.x; ++bx) {
                const BiomeJobKey key{{bx, bz}, i};
                const float d = biome_block_distance(key.block, camera_xz);
                if (!(d < range)) continue;
                if (next.contains(key)) continue;
                BiomeJob j;
                j.key = key;
                j.distance = d;
                next.emplace(key, j);
            }
        }
    }

    // Signatures: a job whose tiles changed is recounted.
    const float reach = biome_reach(biome);
    std::vector<BiomeJob> jobs;
    jobs.reserve(next.size());
    for (auto& [key, j] : next) {
        const BiomeRecipe& r = biome.recipes[key.recipe];
        j.in_range = j.distance < std::min(r.range_m, k_max_biome_range_m);
        const glm::vec2 lo = biome_block_min(key.block) - glm::vec2(reach);
        const glm::vec2 hi = biome_block_min(key.block) + glm::vec2(k_biome_block_m + reach);
        const std::uint64_t sig = biome_tiles_signature(tiles, lo, hi);
        if (sig != j.signature) j.count.reset();
        j.signature = sig;
        jobs.push_back(j);
    }
    std::ranges::sort(jobs, [&](const BiomeJob& a, const BiomeJob& b) { return before(a, b, biome); });

    // Admission: the longest counted prefix that fits.
    std::vector<BiomeJobKey> was;
    for (const BiomeJob& j : jobs_) {
        if (j.admitted) was.push_back(j.key);
    }
    std::uint64_t used = 0;
    std::uint64_t arena = 0;
    std::uint32_t dropped = 0;
    bool open = true;          // still inside the admissible prefix
    bool full = false;         // a budget stopped the prefix
    bool arena_full = false;   // the arena's
    for (BiomeJob& j : jobs) {
        j.admitted = false;
        if (!open) {
            if (full && j.count) ++dropped;
            continue;
        }
        if (!j.count) {
            open = false;
            continue;
        }
        const std::uint64_t parts = j.key.recipe < recipe_parts.size() ? recipe_parts[j.key.recipe] : 0U;
        const std::uint64_t arena_cost = std::uint64_t{j.chunks()} * parts;
        const bool over_pool = used + j.chunks() > config_.budget_chunks;
        const bool over_arena = arena + arena_cost > config_.arena_budget_chunks;
        if (over_pool || over_arena) {
            open = false;
            full = true;
            arena_full = !over_pool;
            ++dropped;
            continue;
        }
        used += j.chunks();
        arena += arena_cost;
        j.admitted = true;
    }
    jobs_ = std::move(jobs);
    admitted_chunks_ = static_cast<std::uint32_t>(used);
    admitted_arena_chunks_ = static_cast<std::uint32_t>(arena);
    dropped_ = dropped;
    if (dropped > 0 && !arena_full && !warned_budget_) {
        std::fprintf(stderr,
                     "[warn] biome: placements need more than the instance budget of %u chunks (%u "
                     "instances); the farthest blocks and lowest-priority recipes are dropped\n",
                     config_.budget_chunks, config_.budget_chunks * k_biome_chunk_instances);
        warned_budget_ = true;
    }
    if (dropped > 0 && arena_full && !warned_arena_) {
        std::fprintf(stderr,
                     "[warn] biome: drawing the placements needs more than the arena of %llu part-instances "
                     "(render setting biome.arena_instances); the farthest blocks and lowest-priority recipes "
                     "are dropped\n",
                     static_cast<unsigned long long>(config_.arena_budget_chunks) * k_biome_chunk_instances);
        warned_arena_ = true;
    }
    std::vector<BiomeJobKey> now;
    for (const BiomeJob& j : jobs_) {
        if (j.admitted) now.push_back(j.key);
    }
    std::ranges::sort(was);
    std::ranges::sort(now);
    return was != now;
}

void BiomeBlockPlanner::set_count(const BiomeJobKey& key, std::uint64_t signature, std::uint32_t count) {
    for (BiomeJob& j : jobs_) {
        if (j.key == key && j.signature == signature) {
            j.count = count;
            return;
        }
    }
}

} // namespace engine::scene
