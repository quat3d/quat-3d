#pragma once

// Terrain layer texture sets (ROADMAP R26.2): a PBR texture set (photo-
// scanned albedo, normal, roughness, ambient occlusion and displacement
// maps, e.g. a CC0 Poly Haven texture) cooked into the three KTX2 files the
// terrain material's texture arrays are built from:
//
//   albedo.ktx2  sRGB colour                       -> BC7 / ASTC 4x4 / RGBA8
//   normal.ktx2  tangent X / Y (+Y along +v, i.e.  -> BC5 / ASTC 4x4 (RA)
//                down the image; OpenGL-convention
//                sources are flipped)
//   packed.ktx2  R roughness, G occlusion,         -> BC7 / ASTC 4x4 / RGBA8
//                B height (normalised to 0..1)
//
// Every output is `size` x `size` (a power of two, so all sets of one cook
// share a mip chain and can be array slices together), with full mip chains
// in linear light (normals renormalised), Basis UASTC + Zstd.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>

#include "engine/cook/gltf_cooker.hpp"
#include "engine/core/error.hpp"

namespace engine::cook {

// Version of the cooked output: bumped with any change to what the cook
// writes (algorithms, calibration maths, layouts), so a fetch stamp that
// records it re-cooks stale sets (scripts/fetch-polyhaven.py reads it from
// `quat-cook --terrain-layer-version`).
// 2: albedo calibration; colour resampled and calibrated in linear light.
inline constexpr int terrain_layer_cook_version = 2;

struct TerrainLayerSources {
    std::filesystem::path albedo;    // required (sRGB)
    std::filesystem::path normal;    // required
    bool                  normal_opengl = true; // +Y up in the image (Poly Haven nor_gl)
    // Either an ARM map (R occlusion, G roughness, B metallic, as glTF / Poly
    // Haven pack it) or separate roughness / occlusion maps; missing ones
    // default to roughness 1, occlusion 1.
    std::filesystem::path arm;
    std::filesystem::path roughness;
    std::filesystem::path occlusion;
    std::filesystem::path height;    // displacement; missing: flat 0.5
};

// Albedo calibration. A photo-scanned set is exposed for a good-looking
// photograph, not for measured reflectance: Poly Haven's snow_02 averages a
// linear luminance of 0.38 where fresh snow reflects 0.80-0.90, and its
// rocks are tinted by the light they were shot in. The cook rescales the
// albedo so its mean linear luminance is a measured reference value
// (Lagarde, "DONTNOD physically based rendering chart", 2014, after the
// albedo tables it collects: fresh snow 0.80-0.90, bare soil 0.17, green
// grass 0.25, desert sand 0.40), and pulls each texel toward its own
// luminance until the mean colour's saturation is at most `max_saturation`.
// Detail (the texel-to-texel contrast) is kept; texels that would exceed 1
// clip, and the scale is re-solved so the mean still lands on the target.
struct AlbedoCalibration {
    float luminance = 0.0F;      // > 0: target mean linear luminance (Rec. 709)
    float max_saturation = 1.0F; // 0..1: cap of the mean colour's (max - min) / max
};

// Mean linear colour, luminance and saturation of sRGB-encoded RGBA8 texels.
struct AlbedoStats {
    std::array<float, 3> mean_linear{};
    float                luminance = 0.0F;
    float                saturation = 0.0F;
};
[[nodiscard]] AlbedoStats albedo_stats(std::span<const std::byte> srgb_rgba8);

struct TerrainLayerCookOptions {
    std::uint32_t size = 1024; // output side, power of two
    AlbedoCalibration albedo;
    TextureCookOptions textures = [] {
        TextureCookOptions t;
        t.color_codec = BasisCodec::uastc; // close-up ground: BC7-grade colour
        t.normal_codec = BasisCodec::uastc;
        return t;
    }();
};

struct TerrainLayerCookStats {
    std::uint64_t input_bytes  = 0;
    std::uint64_t output_bytes = 0;
};

// Cooks the set into `out_dir` (created if needed): albedo.ktx2, normal.ktx2,
// packed.ktx2.
[[nodiscard]] std::expected<TerrainLayerCookStats, core::Error>
cook_terrain_layer(const TerrainLayerSources& sources, const std::filesystem::path& out_dir,
                   const TerrainLayerCookOptions& options = {});

} // namespace engine::cook
