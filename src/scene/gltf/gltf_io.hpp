#pragma once

// glTF parsing, validation and buffer access shared by the runtime loader
// (src/scene/gltf/) and the offline cooker (src/cook/). Only fastgltf types:
// no ECS, renderer or Vulkan dependencies (library engine_gltf_io).
//
//   validate.cpp        parse_gltf(), validate_asset()
//   external_sources.cpp  load_external_sources(), read_gltf_file(): confined files
//   meshopt_decode.cpp  EXT_meshopt_compression buffer views
//   gltf_source.cpp     data source bytes, texture image selection

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <fastgltf/core.hpp>
#include <fastgltf/types.hpp>

#include "engine/asset/texture_data.hpp"
#include "engine/core/error.hpp"

namespace engine::scene::gltf_detail {

[[nodiscard]] inline std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// No Options::GenerateMeshIndices: fastgltf runs it during parsing, before
// validate_asset() can range-check the accessor indices it dereferences.
// Non-indexed primitives get sequential indices in mesh.cpp instead.
// No Options::LoadExternalBuffers / LoadExternalImages either: fastgltf would
// open `directory / uri` as written, `..` and absolute paths included;
// parse_gltf() loads external files itself (load_external_sources).
inline constexpr auto kLoadOptions = fastgltf::Options::None;

// glTF extensions the loader understands: material extensions, KTX2/Basis
// textures, and meshoptimizer-compressed / quantised geometry (quantised
// attributes are dequantised to the float vertex layout on extraction).
inline constexpr auto kParserExtensions = fastgltf::Extensions::KHR_materials_transmission |
                                          fastgltf::Extensions::KHR_materials_ior |
                                          fastgltf::Extensions::KHR_materials_volume |
                                          fastgltf::Extensions::KHR_texture_transform |
                                          fastgltf::Extensions::KHR_materials_emissive_strength |
                                          fastgltf::Extensions::KHR_materials_clearcoat |
                                          fastgltf::Extensions::KHR_materials_diffuse_transmission |
                                          fastgltf::Extensions::KHR_texture_basisu |
                                          fastgltf::Extensions::EXT_meshopt_compression |
                                          fastgltf::Extensions::KHR_mesh_quantization;

// Element limits for untrusted glTF files (issue #243). An accessor's `count`
// is a number in the JSON: the loaders size arrays from it, and an
// allocation that fails under -fno-exceptions aborts the process. Every
// accessor is first checked against the bytes behind it (validate.cpp), but
// an accessor with no bufferView is zero-filled and has no bytes to check, and
// one accessor can be referenced by many primitives or samplers. So these
// caps hold as well. With them, the CPU-side arrays one file can produce are
// bounded: at most 768 MiB of vertices, 256 MiB of indices and 512 MiB of
// animation keys. All are checked in validate_asset() before anything is
// allocated.
//
// Any accessor's count.
inline constexpr std::size_t k_max_accessor_elements = std::size_t{1} << 26;
// An accessor with no bufferView (zero-filled, possibly with sparse
// overrides; in practice morph-target deltas).
inline constexpr std::size_t k_max_unbacked_accessor_elements = std::size_t{1} << 20;
// Vertices over all primitives of one file (each is extracted once, and the
// merged MeshData is their concatenation). This also keeps every base vertex
// and vertex index within 32 bits.
inline constexpr std::size_t k_max_vertices = std::size_t{1} << 24;
// Triangle-list indices over all primitives of one file (a non-indexed
// primitive counts its vertices). QUAT_mesh_lod levels are added to a mesh's
// index buffer under the same limit (mesh_lod.cpp).
inline constexpr std::size_t k_max_indices = std::size_t{1} << 26;
// Morph targets per mesh, and target vertex deltas (each target's vertex
// count, over all targets of all primitives of one file): at most 320 MiB of
// deltas even when no delta is zero (the loader keeps only non-zero ones).
inline constexpr std::size_t k_max_morph_targets = 256;
inline constexpr std::size_t k_max_morph_elements = std::size_t{1} << 23;
// Animation sampler keys and values (input plus output counts) over all
// samplers of one file.
inline constexpr std::size_t k_max_animation_elements = std::size_t{1} << 25;

// validate.cpp
[[nodiscard]] std::expected<void, core::Error> validate_asset(const fastgltf::Asset& asset);
// The `extras` of a glTF's materials, as minified JSON text ("" when a
// material has none), indexed like Asset::materials. fastgltf parses extras
// only through a callback; the engine reads its own keys from them
// (quat_seasonal, R25.2) and the cooker writes them back.
struct GltfExtras {
    std::vector<std::string> materials;
};
inline constexpr std::size_t k_max_extras_bytes = std::size_t{1} << 16; // per object

// External buffer and image files (#363). Each local URI is resolved against
// `base_dir` (the glTF's folder) and must lie inside `uri_root` — the project
// root when the caller knows it; empty = the game project holding the glTF
// (the nearest folder at or above it with game.json), else `base_dir` —
// symlinks included (core::resolve_project_path). Absolute URIs are refused;
// the error names the root and how it was chosen.
// data: URIs are decoded by the parser (bounded by the glTF file itself);
// other schemes (http/https) stay unloaded and fail where they are read.
// Read sizes are capped per file and per glTF.
inline constexpr std::uint64_t k_max_external_file_bytes = std::uint64_t{1} << 30;
inline constexpr std::uint64_t k_max_external_total_bytes = std::uint64_t{1} << 31;
[[nodiscard]] std::expected<void, core::Error>
load_external_sources(fastgltf::Asset& asset, const std::filesystem::path& base_dir,
                      const std::filesystem::path& uri_root);

// The glTF / GLB file itself (#385). With a `root` (the scene's project), the
// file must lie inside it and is read through core::read_confined: walked
// from the root, so a directory swapped for a symlink cannot redirect the
// read. Without one (a file an operator named directly) it is read by path.
// At most k_max_external_file_bytes.
[[nodiscard]] std::expected<fastgltf::GltfDataBuffer, core::Error>
read_gltf_file(const std::filesystem::path& file, const std::filesystem::path& root);

// Parse with kParserExtensions / kLoadOptions, load the external files
// (load_external_sources, confined under `uri_root`), decode
// EXT_meshopt_compression views, then validate_asset(): the one entry every
// loader path goes through. With `extras`, the materials' extras are collected
// too (an object's extras larger than k_max_extras_bytes are dropped).
[[nodiscard]] std::expected<fastgltf::Asset, core::Error>
parse_gltf(fastgltf::GltfDataBuffer& data, const std::filesystem::path& base_dir,
           GltfExtras* extras = nullptr, const std::filesystem::path& uri_root = {});

// meshopt_decode.cpp — replaces every compressed bufferView with a decoded
// buffer (fallback buffers are left unreferenced). The decoded bytes of all
// views together may not exceed `max_total_bytes`.
inline constexpr std::uint64_t k_max_meshopt_decoded_bytes = std::uint64_t{1} << 30;
[[nodiscard]] std::expected<void, core::Error>
decode_meshopt_buffers(fastgltf::Asset& asset,
                       std::uint64_t max_total_bytes = k_max_meshopt_decoded_bytes);

// gltf_source.cpp — the loaded bytes behind a buffer or image data source.
[[nodiscard]] std::expected<std::span<const std::byte>, core::Error>
data_source_bytes(const fastgltf::Asset& asset, const fastgltf::DataSource& source);
// The glTF image a texture samples: its KHR_texture_basisu source when
// present (the core `source` is then only a fallback for other viewers).
[[nodiscard]] std::optional<std::size_t> texture_image(const fastgltf::Texture& texture);

// How materials sample each image: sRGB when used as base colour / emissive;
// role normal or single_channel only when that is the image's sole use.
// `fallback` marks the core `source` of a KHR_texture_basisu texture; such an
// image needs no decoding unless something else samples it.
// `alpha_test_cutoff` is the alphaCutoff of an alphaMode MASK material using
// the image as base colour (the lowest, when several do: it keeps the most
// coverage); its mips then preserve alpha-test coverage
// (engine/asset/alpha_coverage.hpp), at load and when cooked.
struct ImageUsage {
    asset::TextureRole       role        = asset::TextureRole::color;
    asset::TextureColorSpace color_space = asset::TextureColorSpace::linear;
    bool                     sampled     = false;
    bool                     fallback    = false;
    std::optional<float>     alpha_test_cutoff;
};
// `extras` (the materials' extras, when parsed) adds the parallax height maps
// (engine/asset/material_parallax.hpp) as single-channel linear data.
[[nodiscard]] std::vector<ImageUsage> image_usages(const fastgltf::Asset& asset,
                                                   const GltfExtras* extras = nullptr);

} // namespace engine::scene::gltf_detail
