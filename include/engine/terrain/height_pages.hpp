#pragma once

// Height pages and the composite terrain height (ROADMAP R27.2).
//
// The far-field LOD draws one continuous height function H over a pyramid of
// height pages: the streamed near tiles (full resolution) and a few
// camera-centred far-field levels (coarse, covering the horizon). This file
// is the CPU reference of that function — renderer::TerrainCdlod evaluates
// the same expression in lib/terrain_cdlod.slang, and the tests compare.
//
// Coordinates are the CDLOD lattice: one unit is one leaf quad (the near
// tiles' texel spacing), and lattice index 0 is tile (0,0)'s minimum corner,
// so tile c spans [c * Q, (c + 1) * Q) with Q = cdlod quads per tile. Every
// page texel sits on the lattice at origin + texel * step.
//
//   F(p) = far levels blended coarse -> fine, each faded out over a band at
//          its footprint edge (the coarsest is used everywhere)
//   w(p) = min over the 3x3 tiles t around p of
//          max(presence_t, smoothstep(0, band, dist(p, tile_t)))
//   H(p) = lerp(F(p), N(p), w(p)), N = the loaded tile containing p
//
// presence_t is 0 for a tile that is not loaded and fades 0 -> 1 after one
// streams in (and back before it is dropped), so near detail never pops; the
// spatial ramp blends the loaded window into the far field. H depends on the
// position only — not on which node or pass evaluates it — which is what
// makes CDLOD's morph crack-free across levels and sources.
//
// Node bounds come from a min/max pyramid per page (PageBounds): conservative
// bounds of every height H can take over a lattice rectangle.

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/terrain/streamer.hpp" // TileCoordLess

namespace engine::terrain {

// Min/max pyramid of a page: 64x64 cells at level 0 down to 1x1.
inline constexpr std::uint32_t page_bounds_cells = 64;
inline constexpr std::uint32_t page_bounds_levels = 7;
inline constexpr std::uint32_t page_bounds_entries = 5461; // sum of 4^k, k = 0..6

// Offset of pyramid level `level` (cells (64 >> level)²) in PageBounds::minmax.
[[nodiscard]] constexpr std::uint32_t page_bounds_offset(std::uint32_t level) {
    std::uint32_t offset = 0;
    for (std::uint32_t k = 0; k < level; ++k) {
        const std::uint32_t c = page_bounds_cells >> k;
        offset += c * c;
    }
    return offset;
}
static_assert(page_bounds_offset(page_bounds_levels) == page_bounds_entries);

// Texels per level-0 cell side for a page of `resolution` texels: the 64
// cells cover the (resolution - 1) texel spans.
[[nodiscard]] constexpr std::uint32_t page_bounds_cell_texels(std::uint32_t resolution) {
    const std::uint32_t spans = resolution > 1 ? resolution - 1 : 1;
    return (spans + page_bounds_cells - 1) / page_bounds_cells;
}

// A square grid of heights (metres, terrain-local: the anchor's y excluded)
// placed on the lattice. Non-owning.
struct HeightPage {
    glm::ivec2         origin{0, 0}; // lattice index of texel (0, 0)
    float              step = 1.0F;  // lattice units between neighbouring texels
    std::uint32_t      resolution = 0;
    std::span<const float> heights;  // resolution², row-major (z rows)

    [[nodiscard]] bool valid() const {
        return resolution > 1 && step > 0.0F &&
               heights.size() == static_cast<std::size_t>(resolution) * resolution;
    }
    // Lattice extent of one side.
    [[nodiscard]] float extent() const { return step * static_cast<float>(resolution - 1); }
    // Bilinear height at lattice position `p`, clamped to the page. Plain
    // lerps on Load()ed texels (not the sampler's fixed-point weights), so the
    // GPU reproduces it to rounding.
    [[nodiscard]] float sample(glm::vec2 p) const;
};

// Level-0 cell (i, j) holds the min (x) and max (y) of the texels in
// [i * B, (i + 1) * B] x [j * B, (j + 1) * B] (B = page_bounds_cell_texels,
// boundaries shared, clamped to the page); each further level reduces 2x2.
// Cells past the page are empty (x > y). terrain_bounds.slang builds the
// same pyramid on the GPU.
struct PageBounds {
    std::vector<glm::vec2> minmax; // page_bounds_entries
    std::uint32_t          cell_texels = 1;
};
[[nodiscard]] PageBounds build_page_bounds(const HeightPage& page);

// Bounds of every bilinear height of `page` over the lattice rectangle
// [lo, hi] (clamped to the page). Empty (x > y) when the page holds nothing.
[[nodiscard]] glm::vec2 query_page_bounds(const PageBounds& bounds, const HeightPage& page,
                                          glm::vec2 lo, glm::vec2 hi);

class HeightComposite {
public:
    // `quads_per_tile` (Q) places tiles on the lattice; `near_band` is the
    // width (lattice units) of the ramp from the loaded window into the far
    // field; each far level fades over `far_band_fraction` of its extent.
    void configure(std::int32_t quads_per_tile, float near_band, float far_band_fraction);

    // Far levels, finest first. The pages (and bounds) must outlive this.
    void set_far_levels(std::span<const HeightPage> pages, std::span<const PageBounds* const> bounds);
    // A loaded tile: its page and how present it is (0..1, the stream fade).
    void set_tile(const glm::ivec2& coord, const HeightPage& page, const PageBounds* bounds,
                  float presence);
    void clear_tiles() { tiles_.clear(); }

    [[nodiscard]] bool has_far() const { return !far_.empty(); }
    [[nodiscard]] std::int32_t quads_per_tile() const { return quads_per_tile_; }
    [[nodiscard]] glm::ivec2 tile_of(glm::vec2 p) const;
    [[nodiscard]] bool tile_loaded(const glm::ivec2& coord) const { return tiles_.contains(coord); }

    // w(p): the weight of the near tiles at `p` (1 without a far field).
    [[nodiscard]] float near_weight(glm::vec2 p) const;
    // F(p) (0 without a far field).
    [[nodiscard]] float far_height(glm::vec2 p) const;
    // H(p), metres (terrain-local).
    [[nodiscard]] float height(glm::vec2 p) const;
    // Conservative bounds (min, max) of H over the lattice rectangle [lo, hi];
    // empty (x > y) when nothing covers it.
    [[nodiscard]] glm::vec2 bounds(glm::vec2 lo, glm::vec2 hi) const;

private:
    struct Far {
        HeightPage        page;
        const PageBounds* bounds = nullptr;
    };
    struct Near {
        HeightPage        page;
        const PageBounds* bounds = nullptr;
        float             presence = 1.0F;
    };
    std::int32_t quads_per_tile_ = 1024;
    float        near_band_ = 256.0F;
    float        far_band_fraction_ = 0.125F;
    std::vector<Far> far_; // finest first
    std::map<glm::ivec2, Near, TileCoordLess> tiles_;

    [[nodiscard]] float near_height(glm::vec2 p) const;
    // Far level k's blend weight at p (1 for the coarsest).
    [[nodiscard]] float far_weight(std::size_t k, glm::vec2 p) const;
    // The finest far level with weight 1 at p: where the coarse -> fine blend starts.
    [[nodiscard]] std::size_t far_start(glm::vec2 p) const;
};

} // namespace engine::terrain
