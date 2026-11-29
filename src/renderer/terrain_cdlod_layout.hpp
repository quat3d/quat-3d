#pragma once

// GPU data contract of the CDLOD terrain (R27.2): mirrors the structs in
// assets/shaders/lib/terrain_cdlod.slang byte for byte (std430). Renderer-
// internal; the CPU reference is engine/terrain/cdlod.hpp + height_pages.hpp.

#include <array>
#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

namespace engine::renderer::cdlod_gpu {

inline constexpr std::uint32_t max_pages = 128;      // sampled-image array size
inline constexpr std::uint32_t max_far_levels = 4;
inline constexpr std::uint32_t tile_grid = 32;       // tiles per side of the lookup grid
inline constexpr std::uint32_t max_roots = 1024;
inline constexpr std::uint32_t max_levels = 16;
inline constexpr std::uint32_t views = 2;            // 0 camera, 1 shadow casters
inline constexpr std::uint32_t far_bucket = max_pages; // buckets 0..127 = page slots
inline constexpr std::uint32_t buckets = max_pages + 1;
inline constexpr std::uint32_t patch_capacity = 16384; // per view
inline constexpr std::uint32_t node_capacity = 8192;   // per breadth-first level list
inline constexpr std::uint32_t no_page = 0xffffffffU;

inline constexpr std::uint32_t flag_far_field = 1U;

struct PageGpu {
    glm::ivec2    origin{0};     // lattice index of texel (0, 0)
    float         step = 1.0F;   // lattice units per texel
    std::uint32_t resolution = 0;
    std::uint32_t bounds_offset = 0; // float2 entries into the bounds buffer
    std::uint32_t cell_texels = 1;
    float         extent = 0.0F;
    std::uint32_t valid = 0;
};
static_assert(sizeof(PageGpu) == 32);

struct HeaderGpu {
    glm::ivec2    origin{0};      // O: tile-aligned lattice origin of this frame
    glm::vec2     eye{0.0F};      // eye lattice position relative to O
    float         eye_height = 0.0F; // metres, terrain-local
    float         quad_m = 1.0F;
    float         near_band = 1.0F;
    float         far_band_fraction = 0.125F;
    std::int32_t  quads_per_tile = 1024;
    std::uint32_t far_count = 0;
    std::uint32_t tile_level = 0;
    std::uint32_t top_level = 0;
    glm::ivec2    grid_origin{0}; // tile coordinate of lookup cell (0, 0)
    std::uint32_t flags = 0;
    float         view_distance = 0.0F;
    std::uint32_t root_count = 0;
    std::uint32_t force_roots = 0; // bounded world: roots always draw
    float         planet_radius = 0.0F; // far-field curvature (m); 0 = flat
    std::uint32_t pad1 = 0;
};
static_assert(sizeof(HeaderGpu) == 80);

struct FrameGpu {
    HeaderGpu                                        header;
    std::array<glm::vec2, max_levels>                lod{};    // range, morph start (m)
    std::array<glm::vec4, views * 6>                 planes{}; // eye-relative metres
    std::array<std::uint32_t, max_far_levels>        far_pages{};
    std::array<std::int32_t, tile_grid * tile_grid>  tile_page{};
    std::array<float, tile_grid * tile_grid>         tile_presence{};
    std::array<PageGpu, max_pages>                   pages{};
    std::array<glm::ivec4, max_roots>                roots{}; // xy corner (absolute), z level
};
static_assert(offsetof(FrameGpu, lod) == 80);
static_assert(offsetof(FrameGpu, planes) == 208);
static_assert(offsetof(FrameGpu, far_pages) == 400);
static_assert(offsetof(FrameGpu, tile_page) == 416);
static_assert(offsetof(FrameGpu, tile_presence) == 4512);
static_assert(offsetof(FrameGpu, pages) == 8608);
static_assert(offsetof(FrameGpu, roots) == 12704);
static_assert(sizeof(FrameGpu) == 29088);

// One selected patch (16x16 quads at grid spacing 2^level).
struct PatchGpu {
    glm::ivec2    corner{0}; // absolute lattice index
    std::uint32_t level = 0;
    std::uint32_t bucket = 0;
};
static_assert(sizeof(PatchGpu) == 16);

// VkDrawIndexedIndirectCommand.
struct DrawCommandGpu {
    std::uint32_t index_count = 0;
    std::uint32_t instance_count = 0;
    std::uint32_t first_index = 0;
    std::int32_t  vertex_offset = 0;
    std::uint32_t first_instance = 0;
};
static_assert(sizeof(DrawCommandGpu) == 20);

// Per view: one indirect command per bucket (read as indirect arguments)...
struct ViewDrawsGpu {
    std::array<DrawCommandGpu, buckets> draws;
};
static_assert(sizeof(ViewDrawsGpu) == 129 * 20);

// ...and where each bucket's patches start in the view's sorted patch list
// (read by the vertex stage).
struct ViewOffsetsGpu {
    std::array<std::uint32_t, buckets> offsets;
    std::uint32_t total = 0;
    std::uint32_t overflow = 0; // patches or nodes dropped (capacity)
    std::uint32_t pad = 0;
};
static_assert(sizeof(ViewOffsetsGpu) == 129 * 4 + 12);

} // namespace engine::renderer::cdlod_gpu
