#pragma once

// The C++ side of the vista shaders' interfaces (TerrainVistaSynth, R26.1):
// terrain_world.slang, terrain_vista_block.slang and
// terrain_vista_compose.slang — uniform blocks, push constants, entry
// points and resources, mirrored field for field. Private to the renderer.

#include <array>
#include <cstdint>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/rhi/shader_reflection.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/terrain_fields.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"

namespace engine::renderer::terrain_vista {

// Mirrors VistaShapeGpu (terrain_vista_common.slang).
struct VistaShapeGpu {
    glm::vec4  a{0};      // noise_scale, noise_per_m, cell_m, origin_m
    glm::vec4  b{0};      // warp, relief_m, inv_relief, detail_m
    glm::vec4  c{0};      // sharpness, damping, gullies, world_inv_cell
    glm::vec4  d{0};      // world_centre, lacunarity, gain, -
    glm::vec4  gully{0};  // gully wavelengths (m)
    glm::vec4  igully{0}; // their reciprocals
    glm::ivec4 e{0};      // octaves, world resolution
};
static_assert(sizeof(VistaShapeGpu) == 112);

// terrain_world.slang WorldParams / Push.
struct WorldUniforms {
    glm::ivec4 grid{0}; // resolution
    glm::vec4  step{0}; // erode_dt, diffusion, uplift_dt, fill
    glm::vec4  misc{0}; // jitter
};
static_assert(sizeof(WorldUniforms) == 48);
struct WorldPush {
    std::uint32_t cur = 0; // bit 1: height half, bit 0: area half
};

// terrain_vista_block.slang BlockParams / Push.
struct BlockUniforms {
    VistaShapeGpu shape;
    glm::ivec4    block{0}; // centre x, z; block resolution; half
};
static_assert(sizeof(BlockUniforms) == 128);
struct BlockPush {
    std::uint32_t cur = 0;
    std::uint32_t relaxed = 0;
    std::uint32_t src = 0;
    std::uint32_t eroded = 0;
};

// terrain_vista_compose.slang ComposeParams.
struct ComposeUniforms {
    VistaShapeGpu shape;
    glm::ivec4    tile{0};   // world tile x, z; tile resolution; block resolution
    glm::ivec4    layout{0}; // overlap, half, blend start
    glm::vec4     scale{0};  // 1 / (2 overlap), 1 / cell²
    glm::vec4     fields{0}; // 1 / deposition scale, 1 / wear scale, 1 / curvature scale
};
static_assert(sizeof(ComposeUniforms) == 176);

enum WorldKernel : std::uint8_t { kw_flow, kw_drainage, kw_height, kw_count };
constexpr std::array<const char*, kw_count> kWorldEntries{"world_flow", "world_drainage",
                                                          "world_height"};
enum WorldResource : std::uint8_t { rw_params, rw_uplift, rw_height, rw_area, rw_inv, rw_count };
constexpr std::array<rhi::BindingRequest, rw_count> kWorldResources{{
    {"g_world_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_uplift", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_height", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_area", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_inv", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

enum BlockKernel : std::uint8_t { kb_init, kb_store, kb_count };
constexpr std::array<const char*, kb_count> kBlockEntries{"vista_block_init", "vista_block_store"};
enum BlockResource : std::uint8_t {
    rb_params, rb_perm, rb_world, rb_height, rb_water, rb_sediment, rb_flux, rb_flow, rb_relax,
    rb_block, rb_count
};
constexpr std::array<rhi::BindingRequest, rb_count> kBlockResources{{
    {"g_block_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_perm", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_world", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_height", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_water", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_sediment", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_flux", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_flow", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_relax", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_block", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

enum ComposeResource : std::uint8_t {
    rc_params, rc_perm, rc_world, rc_block0, rc_block1, rc_block2, rc_block3, rc_height,
    rc_fields, rc_count
};
constexpr std::array<rhi::BindingRequest, rc_count> kComposeResources{{
    {"g_compose", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_perm", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_world", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_block0", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_block1", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_block2", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_block3", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_tile_height", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_tile_fields", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};

[[nodiscard]] inline VistaShapeGpu shape_uniforms(const terrain::VistaShape& k,
                                                  std::uint32_t world_resolution) {
    VistaShapeGpu u;
    u.a = glm::vec4(k.noise_scale, k.noise_per_m, k.cell_m, k.origin_m);
    u.b = glm::vec4(k.warp, k.relief_m, k.inv_relief, k.detail_m);
    u.c = glm::vec4(k.sharpness, k.damping, k.gullies, k.world_inv_cell);
    u.d = glm::vec4(k.world_centre, k.lacunarity, k.gain, 0.0F);
    static_assert(terrain::vista_gully_octaves == 3);
    u.gully = glm::vec4(k.gully_wavelength_m[0], k.gully_wavelength_m[1], k.gully_wavelength_m[2], 0.0F);
    u.igully = glm::vec4(k.gully_inv_wavelength[0], k.gully_inv_wavelength[1],
                         k.gully_inv_wavelength[2], 0.0F);
    u.e = glm::ivec4(k.octaves, static_cast<std::int32_t>(world_resolution), 0, 0);
    return u;
}

[[nodiscard]] inline WorldUniforms world_uniforms(const terrain::VistaParams& p,
                                                  std::uint32_t resolution) {
    const terrain::StreamPowerStep k = terrain::stream_power_step(p);
    WorldUniforms u;
    u.grid = glm::ivec4(static_cast<std::int32_t>(resolution), 0, 0, 0);
    u.step = glm::vec4(k.erode_dt, k.diffusion, k.uplift_dt, k.fill);
    u.misc = glm::vec4(k.jitter, 0.0F, 0.0F, 0.0F);
    return u;
}

[[nodiscard]] inline ComposeUniforms compose_uniforms(const terrain::TerrainParams& p,
                                                      const terrain::VistaShape& shape,
                                                      std::uint32_t world_resolution) {
    const terrain::VistaBlockLayout l = terrain::vista_block_layout(p.resolution);
    ComposeUniforms u;
    u.shape = shape_uniforms(shape, world_resolution);
    u.tile = glm::ivec4(p.world_tile.x, p.world_tile.y, static_cast<std::int32_t>(l.tile_resolution),
                        static_cast<std::int32_t>(l.block_resolution));
    const auto middle = static_cast<std::int32_t>((l.tile_resolution - 1) / 2);
    u.layout = glm::ivec4(static_cast<std::int32_t>(l.overlap), l.half,
                          middle - static_cast<std::int32_t>(l.overlap), 0);
    const float cell = p.tile_size_m / static_cast<float>(l.tile_resolution - 1);
    u.scale = glm::vec4(1.0F / static_cast<float>(2 * l.overlap), 1.0F / (cell * cell), 0.0F, 0.0F);
    u.fields = glm::vec4(1.0F / terrain::field_deposition_scale_m, 1.0F / terrain::field_wear_scale_m,
                         1.0F / terrain::field_curvature_scale, 0.0F);
    return u;
}

} // namespace engine::renderer::terrain_vista
