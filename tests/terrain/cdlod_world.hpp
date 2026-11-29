#pragma once

// A small analytic CDLOD world for the R26.2 tests: 128 m tiles of 65²
// texels (lattice: 64 quads per tile, 2 m per quad), three far-field levels
// (4, 16 and 64 tiles) and a loaded window of near tiles whose heights carry
// detail the far field lacks, so the near/far blend is exercised.

#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "engine/terrain/cdlod.hpp"
#include "engine/terrain/height_pages.hpp"

namespace cdlod_test {

using engine::terrain::HeightComposite;
using engine::terrain::HeightPage;
using engine::terrain::PageBounds;

inline constexpr std::int32_t k_q = 64;      // lattice quads per tile
inline constexpr float k_quad_m = 2.0F;      // metres per lattice unit
inline constexpr std::uint32_t k_res = 65;   // tile and far-level texels

// Terrain-local metres at a lattice position: the far field's shape.
[[nodiscard]] inline float base_height(glm::vec2 l) {
    const glm::vec2 m = l * k_quad_m;
    return 90.0F * std::sin(m.x / 310.0F) * std::cos(m.y / 230.0F) +
           25.0F * std::sin(m.x / 47.0F + m.y / 61.0F) + 100.0F;
}
// The near tiles' extra detail (absent from the far field).
[[nodiscard]] inline float detail_height(glm::vec2 l) {
    const glm::vec2 m = l * k_quad_m;
    return 4.0F * std::sin(m.x / 9.0F) * std::cos(m.y / 7.0F);
}

struct OwnedPage {
    std::vector<float> heights;
    HeightPage         page;
    PageBounds         bounds;
};

[[nodiscard]] inline std::unique_ptr<OwnedPage> make_page(glm::ivec2 origin, float step,
                                                          std::uint32_t res, bool detail) {
    auto out = std::make_unique<OwnedPage>();
    out->heights.resize(static_cast<std::size_t>(res) * res);
    for (std::uint32_t z = 0; z < res; ++z) {
        for (std::uint32_t x = 0; x < res; ++x) {
            const glm::vec2 l = glm::vec2(origin) + glm::vec2(x, z) * step;
            out->heights[static_cast<std::size_t>(z) * res + x] =
                base_height(l) + (detail ? detail_height(l) : 0.0F);
        }
    }
    out->page.origin = origin;
    out->page.step = step;
    out->page.resolution = res;
    out->page.heights = out->heights;
    out->bounds = engine::terrain::build_page_bounds(out->page);
    return out;
}

struct World {
    std::vector<std::unique_ptr<OwnedPage>> far;
    std::map<glm::ivec2, std::unique_ptr<OwnedPage>, engine::terrain::TileCoordLess> tiles;
    HeightComposite composite;

    // Far levels centred on `centre` (lattice); tiles (2r+1)² around
    // `centre_tile`, with `presence` for the outer ring.
    World(glm::ivec2 centre, glm::ivec2 centre_tile, int radius, float outer_presence,
          bool with_far = true) {
        composite.configure(k_q, static_cast<float>(k_q) / 4.0F, 0.125F);
        if (with_far) {
            std::vector<HeightPage> pages;
            std::vector<const PageBounds*> bounds;
            for (std::int32_t i = 0, tiles_wide = 4; i < 3; ++i, tiles_wide *= 4) {
                const std::int32_t extent = tiles_wide * k_q;
                const float step = static_cast<float>(extent) / static_cast<float>(k_res - 1);
                far.push_back(make_page(centre - extent / 2, step, k_res, false));
                pages.push_back(far.back()->page);
                bounds.push_back(&far.back()->bounds);
            }
            composite.set_far_levels(pages, bounds);
        }
        for (int dz = -radius; dz <= radius; ++dz) {
            for (int dx = -radius; dx <= radius; ++dx) {
                const glm::ivec2 c = centre_tile + glm::ivec2(dx, dz);
                auto page = make_page(c * k_q, 1.0F, k_res, true);
                const bool outer = std::abs(dx) == radius || std::abs(dz) == radius;
                composite.set_tile(c, page->page, &page->bounds,
                                   outer && radius > 0 ? outer_presence : 1.0F);
                tiles.emplace(c, std::move(page));
            }
        }
    }
};

[[nodiscard]] inline engine::terrain::CdlodConfig config(bool far_field = true) {
    engine::terrain::CdlodConfig c;
    c.tile_size_m = static_cast<float>(k_q) * k_quad_m;
    c.tile_resolution = k_res;
    c.view_distance_m = 3'000.0F;
    c.far_field = far_field;
    return c;
}

} // namespace cdlod_test
