#pragma once

// TerrainFields — per-texel erosion maps of a vista tile (ROADMAP R26.1),
// read by terrain materials (R26.3) and vegetation placement (R26.6).
//
// Format: one RGBA16 UNORM texel per height texel, same grid as the tile's
// heights (texel (0,0) at the tile's minimum corner, row-major, z rows).
// On the GPU it is a VK_FORMAT_R16G16B16A16_UNORM image beside the R32F
// height image (TerrainSynthPass::Result::fields, shader-read layout); on
// the CPU, Heightmap::fields holds the same 16-bit words (4 per texel). Only
// vista tiles have fields; classic tiles leave them empty.
//
//   R  flow       [0, 1]  moisture / drainage: max(world drainage =
//                         log2(area) / log2(max area), the tile's
//                         simulated water: log2(1 + depth / 1 cm) / 8).
//                         ~0.6+ is a stream bed, ~0.35 a damp hollow.
//   G  deposition [0, 1]  sediment laid down by the tile's hydraulic and
//                         thermal erosion: metres / field_deposition_scale_m
//                         (alluvial fans, valley fill, talus aprons).
//   B  wear       [0, 1]  material removed: metres / field_wear_scale_m
//                         (exposed bedrock, carved channels).
//   A  curvature  [0, 1]  0.5 + 0.5 x clamp(Laplacian / field_curvature_scale):
//                         > 0.5 concave (gullies, valley floors),
//                         < 0.5 convex (ridges, crests). Laplacian in 1/m.
//
// Seams: the eroded heights and simulated water of a tile are blends of the
// erosion blocks it shares with its neighbours (vista_synth.hpp), and the
// pre-erosion field and world drainage are pure functions of world
// coordinates, so every channel agrees on a shared edge — curvature too, as
// the blocks also cover the texel beyond the edge its stencil reads.

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace engine::terrain {

inline constexpr float field_deposition_scale_m = 30.0F;
inline constexpr float field_wear_scale_m = 60.0F;
inline constexpr float field_curvature_scale = 0.08F; // 1/m at full scale

struct TerrainFields {
    std::uint32_t              resolution = 0;
    std::vector<std::uint16_t> texels; // resolution² x {flow, deposition, wear, curvature}

    [[nodiscard]] bool valid() const {
        return resolution > 1 &&
               texels.size() == static_cast<std::size_t>(resolution) * resolution * 4;
    }

    // Decoded texel (clamped to the edge): x = flow, y = deposition,
    // z = wear, w = curvature, each in [0, 1].
    [[nodiscard]] glm::vec4 at(std::int32_t x, std::int32_t z) const {
        const auto r = static_cast<std::int32_t>(resolution);
        x = glm::clamp(x, 0, r - 1);
        z = glm::clamp(z, 0, r - 1);
        const std::size_t i = (static_cast<std::size_t>(z) * resolution + static_cast<std::size_t>(x)) * 4;
        constexpr float inv = 1.0F / 65535.0F;
        return {static_cast<float>(texels[i]) * inv, static_cast<float>(texels[i + 1]) * inv,
                static_cast<float>(texels[i + 2]) * inv, static_cast<float>(texels[i + 3]) * inv};
    }
    [[nodiscard]] float flow(std::int32_t x, std::int32_t z) const { return at(x, z).x; }
    [[nodiscard]] float deposition_m(std::int32_t x, std::int32_t z) const {
        return at(x, z).y * field_deposition_scale_m;
    }
    [[nodiscard]] float wear_m(std::int32_t x, std::int32_t z) const {
        return at(x, z).z * field_wear_scale_m;
    }
    // Signed Laplacian, 1/m (> 0 concave).
    [[nodiscard]] float curvature(std::int32_t x, std::int32_t z) const {
        return (at(x, z).w * 2.0F - 1.0F) * field_curvature_scale;
    }
};

// UNORM16 encoding of a value in [0, 1] (round to nearest; the GPU's
// float -> UNORM conversion rounds the same way).
[[nodiscard]] inline std::uint16_t encode_unorm16(float v) {
    return static_cast<std::uint16_t>(glm::clamp(v, 0.0F, 1.0F) * 65535.0F + 0.5F);
}

} // namespace engine::terrain
