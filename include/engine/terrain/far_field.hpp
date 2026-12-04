#pragma once

// Far-field heightmap levels for the horizon (ROADMAP R27.2).
//
// The far field is a few square levels of coarse heights centred on the
// camera, each four times the extent of the previous (default 8, 32, 128
// and 512 km at 1025², with 2 km tiles), placed on the CDLOD lattice
// (height_pages.hpp) so their texels line up with the near tiles'. They are
// render-only: physics, navigation and grass keep reading the near tiles.
// The nested camera-centred levels, each a fixed texel count over a larger
// extent and blended into the next at its border, follow geometry clipmaps
// (F. Losasso & H. Hoppe, "Geometry Clipmaps: Terrain Rendering Using Nested
// Regular Grids", SIGGRAPH 2004), here as the height source of CDLOD.
//
// Where the heights come from is a FarFieldSource. GeneratorFarField
// evaluates terrain::generate_region on the coarse lattice, without tile
// erosion: for classic terrains the noise field (the near tiles' erosion
// fades to it at their borders), for vista terrains (R27.1) the world pass —
// whose stream-power erosion is the coarse erosion — plus the band-limited
// tile refinement (generate_vista_region).
//
// FarFieldStreamer keeps the levels placed: a level is re-requested once the
// camera has moved more than one snap step (1/8 of its extent) from its
// centre, and the previous heights stay in use until the new ones arrive.
// One request runs at a time: missing levels first (coarsest first, so the
// horizon appears before its detail), then stale ones (finest first).

#include <cstdint>
#include <future>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

#include "engine/terrain/generator.hpp"
#include "engine/terrain/heightmap.hpp"

namespace engine::terrain {

// One far-field level to generate: resolution² heights at
// origin_m + (i, j) * extent_m / (resolution - 1), in metres relative to the
// terrain anchor (the frame of TerrainStreamer::tile_origin: tile (0,0) is
// centred on the anchor).
struct FarFieldRequest {
    glm::vec2     origin_m{0.0F};
    float         extent_m = 0.0F;
    std::uint32_t resolution = 0;
};

class FarFieldSource {
public:
    FarFieldSource() = default;
    virtual ~FarFieldSource() = default;
    FarFieldSource(const FarFieldSource&) = delete;
    FarFieldSource& operator=(const FarFieldSource&) = delete;
    FarFieldSource(FarFieldSource&&) = delete;
    FarFieldSource& operator=(FarFieldSource&&) = delete;

    // Heights (metres, terrain-local) for `request` of the world `params`
    // describes. The result's tile_size_m is the request's extent; an invalid
    // Heightmap means cancelled or failed. May run on another thread.
    [[nodiscard]] virtual std::future<Heightmap> generate(const TerrainParams& params,
                                                          const FarFieldRequest& request,
                                                          CancelToken cancel) = 0;
};

// The default source: generate_region on a worker thread.
class GeneratorFarField final : public FarFieldSource {
public:
    [[nodiscard]] std::future<Heightmap> generate(const TerrainParams& params,
                                                  const FarFieldRequest& request,
                                                  CancelToken cancel) override;
};

struct FarFieldConfig {
    std::uint32_t levels = 4;        // 0 disables the far field
    std::uint32_t resolution = 1025; // texels per side of every level
    std::uint32_t first_extent_tiles = 4; // level 0's extent; each next is x4
};

// Placement of one level on the CDLOD lattice.
struct FarFieldPlacement {
    glm::ivec2    origin{0, 0}; // lattice index of texel (0, 0)
    std::int32_t  step = 1;     // lattice units per texel
    std::uint32_t resolution = 0;

    [[nodiscard]] std::int32_t extent() const {
        return step * static_cast<std::int32_t>(resolution - 1);
    }
    [[nodiscard]] glm::ivec2 centre() const { return origin + extent() / 2; }
    friend bool operator==(const FarFieldPlacement&, const FarFieldPlacement&) = default;
};

class FarFieldStreamer {
public:
    FarFieldStreamer() = default;
    // `base` is the world (its tile size and resolution define the lattice);
    // `source` must outlive the streamer (null: the far field stays empty).
    FarFieldStreamer(TerrainParams base, FarFieldConfig config, FarFieldSource* source);
    ~FarFieldStreamer();
    FarFieldStreamer(FarFieldStreamer&&) noexcept = default;
    FarFieldStreamer& operator=(FarFieldStreamer&&) noexcept = default;
    FarFieldStreamer(const FarFieldStreamer&) = delete;
    FarFieldStreamer& operator=(const FarFieldStreamer&) = delete;

    struct Level {
        FarFieldPlacement placement; // of `map`
        Heightmap         map;       // invalid until the first result
    };

    // Advance for an eye at lattice position `eye`. Returns the indices of
    // levels whose heights changed this call. `block` generates everything
    // the eye needs synchronously (warm-up, tests).
    [[nodiscard]] std::vector<std::uint32_t> update(glm::vec2 eye, bool block = false);

    [[nodiscard]] const std::vector<Level>& levels() const { return levels_; }
    [[nodiscard]] std::uint32_t level_count() const { return config_.levels; }
    // Where level `index` should sit for an eye at `eye`, ignoring hysteresis.
    [[nodiscard]] FarFieldPlacement desired(std::uint32_t index, glm::vec2 eye) const;
    [[nodiscard]] bool busy() const { return job_active_; }
    // Lattice units per metre conversions of the base world.
    [[nodiscard]] std::int32_t quads_per_tile() const { return quads_per_tile_; }
    [[nodiscard]] float quad_m() const { return quad_m_; }

private:
    TerrainParams       base_{};
    FarFieldConfig      config_{};
    FarFieldSource*     source_ = nullptr;
    std::int32_t        quads_per_tile_ = 1024;
    float               quad_m_ = 1.0F;
    std::vector<Level>  levels_;
    std::future<Heightmap> job_;
    std::uint32_t       job_level_ = 0;
    FarFieldPlacement   job_placement_{};
    bool                job_active_ = false;
    std::uint32_t       job_polls_ = 0; // core::async_result_ready
    CancelToken         cancel_;

    [[nodiscard]] bool needs(std::uint32_t index, glm::vec2 eye) const;
    [[nodiscard]] FarFieldRequest request_for(const FarFieldPlacement& p) const;
};

} // namespace engine::terrain
