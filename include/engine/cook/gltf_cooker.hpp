#pragma once

// Offline asset cooker (ROADMAP R17), used by tools/quat-cook. Never linked
// into the game.
//
// cook_gltf() rewrites a glTF/GLB for shipping:
//   * images -> KTX2 with Basis Universal (KHR_texture_basisu), codec per
//     texture role, full mip chains, Zstd on UASTC;
//   * triangle meshes -> meshoptimizer vertex-cache / overdraw / vertex-fetch
//     optimisation,
//     quantised attributes (KHR_mesh_quantization) and the meshopt codecs
//     (EXT_meshopt_compression), optionally simplified to a lower level of
//     detail first, and optionally given coarser levels of detail stored
//     beside it (QUAT_mesh_lod, below);
//   * materials: BLEND foliage optionally rewritten as alpha-tested MASK;
//   * buffers compacted to what the output still references.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

#include "engine/asset/texture_data.hpp"
#include "engine/core/error.hpp"

namespace engine::cook {

// Most levels of detail a cooked primitive carries, LOD 0 included: the
// runtime's asset::max_mesh_lods (engine/asset/mesh_asset.hpp).
inline constexpr std::size_t max_lod_levels = 4;

enum class BasisCodec : std::uint8_t { etc1s, uastc };

struct TextureCookOptions {
    bool       enabled      = true;
    BasisCodec color_codec  = BasisCodec::etc1s; // colour, ORM, occlusion, ...
    BasisCodec normal_codec = BasisCodec::uastc;
    // Store normal maps as X in RGB + Y in alpha (transcodes to BC5). Off
    // keeps plain RGB normals that other glTF viewers read directly.
    bool          normal_xy_layout = true;
    std::uint32_t etc1s_quality    = 128; // 1..255
    std::uint32_t uastc_level      = 2;   // 0 (fastest) .. 4 (slowest)
    // UASTC rate-distortion optimisation (makes Zstd far more effective);
    // lower is higher quality, 0 = off.
    float         uastc_rdo        = 1.0F;
    std::uint32_t zstd_level       = 18;  // UASTC supercompression; 0 = off
    bool          mipmaps          = true;
    std::uint32_t threads          = 0;   // encoder threads; 0 = all cores
};

struct MeshCookOptions {
    bool  optimize           = true;  // vertex cache + overdraw + vertex fetch
    float overdraw_threshold = 1.05F;
    bool  quantize           = true;  // KHR_mesh_quantization
    int   position_bits      = 16;    // exponent-filter mantissa bits (1..24)
    int   normal_bits        = 8;     // octahedral bits: 8 or 16 (also tangents)
    bool  compress           = true;  // EXT_meshopt_compression
    // Level-of-detail reduction: in (0, 1), each cooked primitive keeps about
    // this fraction of its triangles (attribute-aware meshopt_simplify within
    // `simplify_error`, relative to the model's extent, keeping its shape when
    // the bound stops it short of the target; aggregate foliage — many small
    // disconnected cards / needle clusters — is thinned instead: whole cards
    // are kept and grown to keep its coverage, after Cook et al. 2007). 1 = off.
    float simplify_ratio     = 1.0F;
    float simplify_error     = 0.01F;
    // Levels of detail stored beside the (possibly simplified) mesh, LOD 0
    // included: 1 = none, up to max_lod_levels. Level l >= 1 keeps about
    // lod_ratio[l] of LOD 0's triangles, reduced like --simplify: solid
    // geometry within lod_error[l] (relative to the model's extent; a level
    // the bound stops short keeps its shape and misses its budget), aggregate
    // foliage thinned to a nested subset of LOD 0's cards, grown copies of
    // which are appended to the vertex streams. Every level indexes the same
    // vertex buffer; they are written as the primitive's QUAT_mesh_lod
    // extension: {"levels": [{"indices": <accessor>, "error": <absolute
    // error in POSITION units>}, ...]} (levels 1.., in order), listed in
    // extensionsUsed only, so other viewers see LOD 0.
    std::size_t                         lod_count = 1;
    std::array<float, max_lod_levels>   lod_ratio{1.0F, 0.5F, 0.25F, 0.125F};
    std::array<float, max_lod_levels>   lod_error{0.0F, 0.005F, 0.01F, 0.02F};
};

// Material rewrites applied before anything is cooked.
struct MaterialCookOptions {
    // Turn every glTF BLEND material into MASK with this alpha cutoff:
    // scanned foliage is often exported as BLEND, which the engine renders
    // in the (sorted, costlier) forward pass and which casts no cut-out
    // shadows. Unset keeps every alpha mode.
    std::optional<float> blend_to_mask_cutoff;
};

// A uniform scale and an up-axis change applied to every scene: each scene's
// roots move under one new node carrying the scale (and, for a Z-up source, a
// -90 degrees turn about X), so meshes, skins and animations keep their data.
struct SceneCookOptions {
    float scale = 1.0F; // > 0
    bool  z_up  = false;
    [[nodiscard]] bool identity() const { return scale == 1.0F && !z_up; }
};

struct CookOptions {
    SceneCookOptions    scene;
    TextureCookOptions  textures;
    MeshCookOptions     meshes;
    MaterialCookOptions materials;
    // The folder the input's external buffer and image files must lie in
    // (#363; gltf_detail::load_external_sources): typically the project root,
    // so `../Textures/x.png` from a sibling folder cooks. Empty = the game
    // project holding the input (the nearest folder at or above it with
    // game.json), else the input's own folder.
    std::filesystem::path asset_root;
};

struct CookStats {
    std::uint64_t input_bytes        = 0; // .gltf/.glb plus external files
    std::uint64_t output_bytes       = 0;
    std::uint64_t image_bytes_before = 0;
    std::uint64_t image_bytes_after  = 0;
    std::uint64_t mesh_bytes_before  = 0; // vertex + index bytes of rewritten primitives
    std::uint64_t mesh_bytes_after   = 0;
    std::uint32_t images_encoded     = 0;
    std::uint32_t primitives_cooked  = 0;
    std::uint32_t primitives_skipped = 0; // morph targets, shared streams, non-triangles
    std::uint64_t triangles_before   = 0; // of the cooked primitives (--simplify changes it)
    std::uint64_t triangles_after    = 0;
    // Triangles of each level of detail (index = level; [0] = triangles_after).
    std::array<std::uint64_t, max_lod_levels> lod_triangles{};
};

// Cooks `input` into `output` (.glb writes a binary glTF, anything else a
// .gltf with a .bin next to it).
[[nodiscard]] std::expected<CookStats, core::Error>
cook_gltf(const std::filesystem::path& input, const std::filesystem::path& output,
          const CookOptions& options = {});

// One RGBA8 image (`width` x `height`, tightly packed) -> KTX2 bytes, as the
// glTF cook encodes a texture of `role` / `color_space`.
[[nodiscard]] std::expected<std::vector<std::byte>, core::Error>
encode_ktx2(std::span<const std::byte> rgba, std::uint32_t width, std::uint32_t height,
            asset::TextureRole role, asset::TextureColorSpace color_space,
            const TextureCookOptions& options = {});

} // namespace engine::cook
