#pragma once

// Private to the FBX converter (src/cook/fbx/*.cpp, #338).
//
//   fbx_scene.cpp      ufbx load under limits (allocator caps, depth, size),
//                      space conversion (metres, +Y up), precise errors
//   fbx_geometry.cpp   meshes -> triangle primitives (all UV sets, normals,
//                      tangents, four strongest skin influences)
//   fbx_materials.cpp  FBX / Stingray / 3ds Max / Arnold materials -> glTF
//                      metallic-roughness, approximations reported
//   fbx_textures.cpp   embedded and external textures, confined lookup,
//                      decode / channel packing / PNG re-encode
//   fbx_image_codec.cpp  stb_image (TGA/BMP/PSD/PNG/JPEG) + stb_image_write,
//                      compiled with STB_*_STATIC so they cannot clash with the
//                      engine's PNG/JPEG-only instance
//   fbx_animation.cpp  animation stacks baked to linear TRS clips
//   fbx_convert.cpp    nodes, skins, assembly, GLB export, re-validation,
//                      the JSON report

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <fastgltf/types.hpp>

#include "engine/cook/fbx_import.hpp"
#include "engine/core/error.hpp"

struct ufbx_scene;
struct ufbx_mesh;
struct ufbx_material;
struct ufbx_texture;
struct ufbx_skin_deformer;

namespace engine::cook::fbx_detail {

[[nodiscard]] inline std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"quat-cook fbx: " + std::move(what)});
}

// --- fbx_scene.cpp ---------------------------------------------------------

struct SceneDeleter {
    void operator()(ufbx_scene* scene) const noexcept;
};
using ScenePtr = std::unique_ptr<ufbx_scene, SceneDeleter>;

// Loads `input` (size-checked first) with the converter's ufbx options: the
// scene in metres, right-handed +Y up, geometry transforms and pivots folded
// into the geometry, non-standard scale inheritance compensated.
[[nodiscard]] std::expected<ScenePtr, core::Error> load_scene(const std::filesystem::path& input,
                                                              const FbxLimits& limits);

// Fills the file-level part of the report: version, creator, axes, units,
// element counts and the scene's own warnings.
void describe_scene(const ufbx_scene& scene, FbxReport& report);

// "+Z", "-Y", ...
[[nodiscard]] std::string_view axis_name(int ufbx_axis) noexcept;

// --- the GLB being built ----------------------------------------------------

// One binary buffer plus the views / accessors over it.
class GlbBuilder {
public:
    explicit GlbBuilder(fastgltf::Asset& asset) : asset_(asset) {}

    // Appends `bytes` (4-byte aligned) as a new buffer view; returns its index.
    std::size_t add_view(std::span<const std::byte> bytes, std::optional<std::size_t> stride,
                         std::optional<fastgltf::BufferTarget> target);

    // Accessors over freshly appended data. Float vectors get min / max when
    // `bounds` (POSITION requires them).
    std::size_t add_floats(std::span<const float> values, fastgltf::AccessorType type,
                           bool bounds = false, std::optional<fastgltf::BufferTarget> target =
                                                    fastgltf::BufferTarget::ArrayBuffer);
    std::size_t add_u16(std::span<const std::uint16_t> values, fastgltf::AccessorType type,
                        std::optional<fastgltf::BufferTarget> target);
    std::size_t add_u8(std::span<const std::uint8_t> values, fastgltf::AccessorType type,
                       std::optional<fastgltf::BufferTarget> target);
    std::size_t add_indices(std::span<const std::uint32_t> indices);
    // An image stored in the buffer (PNG / JPEG bytes); returns the image index.
    std::size_t add_image(std::span<const std::byte> encoded, fastgltf::MimeType mime,
                          std::string name);

    // Moves the accumulated bytes into asset.buffers[0].
    void finish();

    [[nodiscard]] std::uint64_t bytes() const noexcept { return data_.size(); }

private:
    fastgltf::Asset&       asset_;
    std::vector<std::byte> data_;
};

// --- fbx_textures.cpp -------------------------------------------------------

// Decoded RGBA8 pixels.
struct Pixels {
    std::uint32_t             width = 0;
    std::uint32_t             height = 0;
    std::vector<std::uint8_t> rgba;
};

// fbx_image_codec.cpp: guarded stb decode (TGA, BMP, PSD, PNG, JPEG) of
// untrusted bytes, refusing images over `max_side` or `max_pixels` from the
// header before decoding; PNG encode.
[[nodiscard]] std::expected<Pixels, core::Error> decode_image(std::span<const std::byte> encoded,
                                                              std::uint32_t max_side,
                                                              std::uint64_t max_pixels);
[[nodiscard]] std::expected<std::vector<std::byte>, core::Error> encode_png(const Pixels& pixels);
// "png" / "jpeg" / "tga" / "bmp" / "psd" / "dds" / "tiff" / "exr" / "unknown",
// sniffed from the first bytes (TGA has no signature: by extension).
[[nodiscard]] std::string_view sniff_image(std::span<const std::byte> bytes,
                                           std::string_view extension) noexcept;

// Where a texture's bytes came from.
struct TextureSource {
    std::string                 label;   // file name for the report
    std::vector<std::byte>      bytes;   // the encoded file
    std::string                 format;  // sniff_image()
    // A PNG / JPEG file on disk the GLB may reference by URI (relative to
    // the output directory), instead of embedding a copy.
    std::optional<std::string>  uri;
};

// Resolves every texture the materials use, confined to the texture root.
class TextureResolver {
public:
    TextureResolver(const std::filesystem::path& fbx_dir, const std::filesystem::path& texture_root,
                    const std::filesystem::path& output_dir, const FbxLimits& limits);

    // The texture's source, or why there is none (missing, outside the root,
    // too large). Cached per ufbx texture.
    [[nodiscard]] std::expected<const TextureSource*, std::string> resolve(const ufbx_texture& texture);

    // Distinct textures resolved, by kind (for the report).
    std::uint32_t embedded = 0;
    std::uint32_t external = 0;
    std::uint32_t missing = 0;

private:
    [[nodiscard]] std::optional<std::filesystem::path> find_file(const ufbx_texture& texture);
    void index_root();

    std::filesystem::path fbx_dir_;
    std::filesystem::path root_;
    std::filesystem::path resolved_root_; // root_ with every link followed
    std::filesystem::path output_dir_;
    FbxLimits             limits_;
    bool                  indexed_ = false;
    // Lower-case file name -> files under the root with that name.
    std::unordered_map<std::string, std::vector<std::filesystem::path>> by_name_;
    std::unordered_map<std::uint32_t, std::unique_ptr<TextureSource>>   cache_;
    std::unordered_map<std::uint32_t, std::string>                      errors_;
};

// --- fbx_materials.cpp ------------------------------------------------------

struct MaterialContext {
    fastgltf::Asset& asset;
    GlbBuilder&      glb;
    TextureResolver& textures;
    FbxReport&       report;
    std::uint32_t    max_side;
    std::uint64_t    max_pixels;
    // ufbx texture typed id -> glTF texture index (plain, unmodified use).
    std::unordered_map<std::uint32_t, std::size_t> plain;
    std::optional<std::size_t>                     sampler_repeat;
    std::optional<std::size_t>                     sampler_clamp;
};

// "Stingray PBS", "Phong", ... for a ufbx_shader_type.
[[nodiscard]] std::string_view material_model_name(int shader_type);

// Appends the glTF material for `material` and returns its index.
std::size_t convert_material(const ufbx_material& material, MaterialContext& ctx);

// --- fbx_geometry.cpp -------------------------------------------------------

// A converted ufbx mesh: one glTF mesh, and the glTF skin its nodes use.
struct ConvertedMesh {
    std::size_t                mesh = 0;
    std::optional<std::uint32_t> skin_deformer; // index into scene.skin_deformers
};

struct GeometryContext {
    fastgltf::Asset&   asset;
    GlbBuilder&        glb;
    FbxReport&         report;
    // ufbx material typed id -> glTF material index.
    const std::unordered_map<std::uint32_t, std::size_t>& materials;
    // Running totals against the loader's caps.
    std::uint64_t vertices = 0;
    std::uint64_t indices = 0;
};

[[nodiscard]] std::expected<ConvertedMesh, core::Error> convert_mesh(const ufbx_mesh& mesh,
                                                                     GeometryContext& ctx);

// --- fbx_animation.cpp ------------------------------------------------------

// Bakes every animation stack into a glTF animation over the nodes in
// `node_index` (ufbx node typed id -> glTF node index).
[[nodiscard]] std::expected<void, core::Error>
convert_animations(const ufbx_scene& scene, const std::vector<std::optional<std::size_t>>& node_index,
                   const FbxConvertOptions& options, fastgltf::Asset& asset, GlbBuilder& glb,
                   FbxReport& report);

// Fills report.clips for inspection (baked under `options.limits`, nothing
// written).
void describe_animations(const ufbx_scene& scene, const FbxConvertOptions& options, FbxReport& report);

} // namespace engine::cook::fbx_detail
