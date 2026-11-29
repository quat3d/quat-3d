#include "engine/terrain/height_pages.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace engine::terrain {

namespace {

constexpr glm::vec2 k_empty{std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest()};

[[nodiscard]] glm::vec2 merge(glm::vec2 a, glm::vec2 b) {
    return {std::min(a.x, b.x), std::max(a.y, b.y)};
}

// GLSL smoothstep, written as lib/terrain_cdlod.slang writes it.
[[nodiscard]] float smooth01(float edge1, float x) {
    const float t = std::clamp(x / edge1, 0.0F, 1.0F);
    return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] float lerpf(float a, float b, float t) { return a + t * (b - a); }

// Distance from `p` to the square [lo, lo + size]² (0 inside).
[[nodiscard]] float rect_distance(glm::vec2 p, glm::vec2 lo, float size) {
    const glm::vec2 d = glm::max(glm::max(lo - p, p - (lo + size)), glm::vec2(0.0F));
    return std::sqrt(d.x * d.x + d.y * d.y);
}

} // namespace

float HeightPage::sample(glm::vec2 p) const {
    const auto last = static_cast<float>(resolution - 1);
    const float tx = std::clamp((p.x - static_cast<float>(origin.x)) / step, 0.0F, last);
    const float tz = std::clamp((p.y - static_cast<float>(origin.y)) / step, 0.0F, last);
    const auto x0 = std::min(static_cast<std::uint32_t>(tx), resolution - 2);
    const auto z0 = std::min(static_cast<std::uint32_t>(tz), resolution - 2);
    const float fx = tx - static_cast<float>(x0);
    const float fz = tz - static_cast<float>(z0);
    const std::size_t i = static_cast<std::size_t>(z0) * resolution + x0;
    const float h00 = heights[i];
    const float h10 = heights[i + 1];
    const float h01 = heights[i + resolution];
    const float h11 = heights[i + resolution + 1];
    return lerpf(lerpf(h00, h10, fx), lerpf(h01, h11, fx), fz);
}

PageBounds build_page_bounds(const HeightPage& page) {
    PageBounds out;
    out.minmax.assign(page_bounds_entries, k_empty);
    if (!page.valid()) return out;
    const std::uint32_t b = page_bounds_cell_texels(page.resolution);
    out.cell_texels = b;
    const std::uint32_t last = page.resolution - 1;
    const std::uint32_t c = page_bounds_cells;
    for (std::uint32_t j = 0; j < c; ++j) {
        for (std::uint32_t i = 0; i < c; ++i) {
            const std::uint32_t x0 = i * b;
            const std::uint32_t z0 = j * b;
            if (x0 > last || z0 > last) continue; // past the page: empty
            const std::uint32_t x1 = std::min(x0 + b, last);
            const std::uint32_t z1 = std::min(z0 + b, last);
            glm::vec2 mm = k_empty;
            for (std::uint32_t z = z0; z <= z1; ++z) {
                for (std::uint32_t x = x0; x <= x1; ++x) {
                    const float h = page.heights[static_cast<std::size_t>(z) * page.resolution + x];
                    mm = merge(mm, glm::vec2(h, h));
                }
            }
            out.minmax[static_cast<std::size_t>(j) * c + i] = mm;
        }
    }
    for (std::uint32_t level = 1; level < page_bounds_levels; ++level) {
        const std::uint32_t n = page_bounds_cells >> level;
        const std::uint32_t src = page_bounds_offset(level - 1);
        const std::uint32_t dst = page_bounds_offset(level);
        for (std::uint32_t j = 0; j < n; ++j) {
            for (std::uint32_t i = 0; i < n; ++i) {
                const auto at = [&](std::uint32_t x, std::uint32_t z) {
                    return out.minmax[src + static_cast<std::size_t>(z) * (n * 2) + x];
                };
                out.minmax[dst + static_cast<std::size_t>(j) * n + i] =
                    merge(merge(at(2 * i, 2 * j), at(2 * i + 1, 2 * j)),
                          merge(at(2 * i, 2 * j + 1), at(2 * i + 1, 2 * j + 1)));
            }
        }
    }
    return out;
}

glm::vec2 query_page_bounds(const PageBounds& bounds, const HeightPage& page, glm::vec2 lo,
                            glm::vec2 hi) {
    if (!page.valid() || bounds.minmax.size() != page_bounds_entries) return k_empty;
    const auto last = static_cast<float>(page.resolution - 1);
    const glm::vec2 org(static_cast<float>(page.origin.x), static_cast<float>(page.origin.y));
    // Texels whose bilinear footprint reaches the rectangle.
    const glm::vec2 t0 = glm::clamp((lo - org) / page.step, glm::vec2(0.0F), glm::vec2(last));
    const glm::vec2 t1 = glm::clamp((hi - org) / page.step, glm::vec2(0.0F), glm::vec2(last));
    const auto ix0 = static_cast<std::uint32_t>(std::floor(t0.x));
    const auto iz0 = static_cast<std::uint32_t>(std::floor(t0.y));
    const auto ix1 = static_cast<std::uint32_t>(std::ceil(t1.x));
    const auto iz1 = static_cast<std::uint32_t>(std::ceil(t1.y));
    const std::uint32_t span = std::max(ix1 - ix0, iz1 - iz0);
    // The finest level whose cells span the rectangle: at most 2x2 cells.
    std::uint32_t level = 0;
    while (level + 1 < page_bounds_levels && (bounds.cell_texels << level) < span) ++level;
    const std::uint32_t cell = bounds.cell_texels << level;
    const std::uint32_t n = page_bounds_cells >> level;
    const auto cell_of = [&](std::uint32_t t) { return std::min(t / cell, n - 1); };
    const std::uint32_t cx0 = cell_of(ix0);
    const std::uint32_t cz0 = cell_of(iz0);
    const std::uint32_t cx1 = cell_of(ix1 > ix0 ? ix1 - 1 : ix0);
    const std::uint32_t cz1 = cell_of(iz1 > iz0 ? iz1 - 1 : iz0);
    const std::uint32_t base = page_bounds_offset(level);
    glm::vec2 mm = k_empty;
    for (std::uint32_t z = cz0; z <= cz1; ++z) {
        for (std::uint32_t x = cx0; x <= cx1; ++x) {
            mm = merge(mm, bounds.minmax[base + static_cast<std::size_t>(z) * n + x]);
        }
    }
    return mm;
}

void HeightComposite::configure(std::int32_t quads_per_tile, float near_band,
                                float far_band_fraction) {
    quads_per_tile_ = std::max(quads_per_tile, 1);
    near_band_ = std::max(near_band, 1.0F);
    far_band_fraction_ = std::clamp(far_band_fraction, 0.01F, 0.5F);
}

void HeightComposite::set_far_levels(std::span<const HeightPage> pages,
                                     std::span<const PageBounds* const> bounds) {
    far_.clear();
    for (std::size_t i = 0; i < pages.size(); ++i) {
        if (!pages[i].valid()) continue;
        far_.push_back({pages[i], i < bounds.size() ? bounds[i] : nullptr});
    }
}

void HeightComposite::set_tile(const glm::ivec2& coord, const HeightPage& page,
                               const PageBounds* bounds, float presence) {
    tiles_[coord] = Near{page, bounds, std::clamp(presence, 0.0F, 1.0F)};
}

glm::ivec2 HeightComposite::tile_of(glm::vec2 p) const {
    const auto q = static_cast<float>(quads_per_tile_);
    return {static_cast<std::int32_t>(std::floor(p.x / q)),
            static_cast<std::int32_t>(std::floor(p.y / q))};
}

float HeightComposite::near_weight(glm::vec2 p) const {
    if (far_.empty()) return 1.0F;
    const glm::ivec2 c = tile_of(p);
    const auto q = static_cast<float>(quads_per_tile_);
    float w = 1.0F;
    for (std::int32_t dz = -1; dz <= 1; ++dz) {
        for (std::int32_t dx = -1; dx <= 1; ++dx) {
            const glm::ivec2 t = c + glm::ivec2(dx, dz);
            const auto it = tiles_.find(t);
            const float presence = it == tiles_.end() ? 0.0F : it->second.presence;
            if (presence >= 1.0F) continue;
            const glm::vec2 lo(static_cast<float>(t.x) * q, static_cast<float>(t.y) * q);
            const float ramp = smooth01(near_band_, rect_distance(p, lo, q));
            w = std::min(w, std::max(presence, ramp));
        }
    }
    return w;
}

float HeightComposite::far_weight(std::size_t k, glm::vec2 p) const {
    if (k + 1 == far_.size()) return 1.0F; // the coarsest level covers everything
    const HeightPage& page = far_[k].page;
    const float extent = page.extent();
    const glm::vec2 lo(static_cast<float>(page.origin.x), static_cast<float>(page.origin.y));
    const glm::vec2 inside = glm::min(p - lo, (lo + extent) - p);
    return smooth01(extent * far_band_fraction_, std::min(inside.x, inside.y));
}

std::size_t HeightComposite::far_start(glm::vec2 p) const {
    std::size_t k = 0;
    while (far_weight(k, p) < 1.0F) ++k; // terminates at the coarsest (weight 1)
    return k;
}

float HeightComposite::far_height(glm::vec2 p) const {
    if (far_.empty()) return 0.0F;
    // Coarse -> fine from the finest level fully covering p: the coarser ones
    // are overwritten there (lerp by 1), so they are not sampled at all.
    std::size_t k = far_start(p);
    float f = far_[k].page.sample(p);
    while (k-- > 0) {
        const float v = far_weight(k, p);
        if (v <= 0.0F) continue;
        f = lerpf(f, far_[k].page.sample(p), v);
    }
    return f;
}

float HeightComposite::near_height(glm::vec2 p) const {
    const auto it = tiles_.find(tile_of(p));
    return it == tiles_.end() ? 0.0F : it->second.page.sample(p);
}

float HeightComposite::height(glm::vec2 p) const {
    if (far_.empty()) return near_height(p);
    const float w = near_weight(p);
    if (w <= 0.0F) return far_height(p);
    if (w >= 1.0F) return near_height(p);
    return lerpf(far_height(p), near_height(p), w);
}

glm::vec2 HeightComposite::bounds(glm::vec2 lo, glm::vec2 hi) const {
    glm::vec2 mm = k_empty;
    for (const Far& f : far_) {
        const float extent = f.page.extent();
        const glm::vec2 org(static_cast<float>(f.page.origin.x), static_cast<float>(f.page.origin.y));
        // Levels past their footprint only clamp to the edge; the coarsest
        // one is used everywhere.
        const bool overlaps = hi.x >= org.x && hi.y >= org.y && lo.x <= org.x + extent &&
                              lo.y <= org.y + extent;
        if (!overlaps && &f != &far_.back()) continue;
        if (f.bounds != nullptr) mm = merge(mm, query_page_bounds(*f.bounds, f.page, lo, hi));
    }
    const glm::ivec2 t0 = tile_of(lo);
    const glm::ivec2 t1 = tile_of(hi);
    for (const auto& [coord, tile] : tiles_) {
        if (coord.x < t0.x || coord.x > t1.x || coord.y < t0.y || coord.y > t1.y) continue;
        if (tile.bounds != nullptr) mm = merge(mm, query_page_bounds(*tile.bounds, tile.page, lo, hi));
    }
    return mm;
}

} // namespace engine::terrain
