#pragma once

// FBX -> glTF conversion (#338), used by tools/quat-cook (`--fbx`) and the
// asset importer. Never linked into the game: the engine keeps one runtime
// model path, glTF, and an FBX file becomes a .glb that the same validated
// loader reads.
//
// The FBX file is parsed with ufbx (vendored, src/cook/vendor/ufbx) under
// limits (file size, parser memory and allocation count, hierarchy depth),
// converted to metres and right-handed +Y up, and written as a binary glTF:
//   * meshes: triangulated, split per material, every UV set (TEXCOORD_n, V
//     flipped to glTF's top-left origin), normals, tangents when the file
//     has them, skin influences reduced to the four strongest and
//     renormalised;
//   * skins: one glTF skin per FBX skin deformer, inverse bind matrices from
//     the clusters' bind (geometry-to-bone) matrices;
//   * animation stacks: one glTF animation each, baked to linear
//     translation / rotation / scale keys in the nodes' local space;
//   * materials: Stingray PBS, 3ds Max Physical / PBR, Arnold and OSL
//     standard surface map to metallic-roughness; Lambert and Phong are
//     approximated; every approximation is reported;
//   * textures: embedded ones are stored in the GLB; external PNG / JPEG
//     files are referenced by relative URI; TGA / BMP / PSD are decoded and
//     stored as PNG; channels that glTF packs (metallic + roughness, opacity
//     in base colour alpha) are packed into new PNGs.
// The written GLB is parsed again with the runtime's validating parser
// before the conversion counts as done.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::cook {

// Caps on one untrusted FBX file.
struct FbxLimits {
    std::uint64_t max_file_bytes   = std::uint64_t{1} << 30; // 1 GiB
    // ufbx's whole memory budget for one file: split evenly between its
    // temporary and result allocators, for loading and again for baking each
    // animation stack (baking runs after the load, while the scene is held).
    std::uint64_t max_parser_bytes = std::uint64_t{2} << 30; // 2 GiB
    std::uint64_t max_allocations  = std::uint64_t{1} << 26; // split the same way
    std::uint32_t max_node_depth   = 256;
    // One texture file read for embedding or packing.
    std::uint64_t max_texture_bytes = std::uint64_t{256} << 20;
    std::uint32_t max_texture_side  = 16384;
    std::uint64_t max_texture_pixels = std::uint64_t{1} << 28;
    // Files visited while looking for a texture under the texture root.
    std::uint32_t max_indexed_files = 200000;
    // Baked animation length per stack (longer stacks are refused).
    double        max_clip_seconds = 3600.0;
};

struct FbxConvertOptions {
    FbxLimits limits;
    // Directory tree external textures may be read from (they are looked up
    // by relative path, then by file name). Default: the FBX file's folder.
    std::optional<std::filesystem::path> texture_root;
    // Resampling rate for curves that are not already linear keys.
    double resample_rate = 30.0;
};

struct FbxMeshInfo {
    std::string   name;
    std::uint32_t vertices = 0;  // after welding identical corners
    std::uint32_t triangles = 0;
    std::uint32_t uv_sets = 0;
    std::uint32_t materials = 0;
    bool          skinned = false;
    bool          tangents = false;
};

struct FbxSkinInfo {
    std::string   mesh;
    std::uint32_t joints = 0;
    std::uint32_t max_influences = 0;    // per vertex, in the file
    std::uint32_t reduced_vertices = 0;  // vertices that had more than 4
};

struct FbxClipInfo {
    std::string   name;
    double        seconds = 0.0;
    std::uint32_t nodes = 0; // nodes the clip animates
};

struct FbxMaterialInfo {
    std::string name;
    std::string model;   // "Stingray PBS", "Phong", ...
    bool        approximated = false;
};

struct FbxReport {
    std::uint32_t file_version = 0; // 7400 for FBX 7.4
    bool          ascii = false;
    std::string   creator;
    std::string   source_up_axis;   // "+Z"
    std::string   source_front_axis;
    double        source_unit_meters = 1.0;
    bool          axes_converted = false;
    bool          units_converted = false;
    std::vector<FbxMeshInfo>     meshes;
    std::vector<FbxSkinInfo>     skins;
    std::vector<FbxClipInfo>     clips;
    std::vector<FbxMaterialInfo> materials;
    std::uint32_t nodes = 0;
    std::uint32_t textures_embedded = 0;
    std::uint32_t textures_external = 0;
    std::uint32_t textures_missing = 0;
    // Everything changed or approximated, one sentence each.
    std::vector<std::string> notes;
};

// Parses `input` and describes it (meshes, skins, clips, materials, axes,
// units) without writing anything. Materials and textures are not
// converted, so `notes` holds only file-level facts.
[[nodiscard]] std::expected<FbxReport, core::Error>
inspect_fbx(const std::filesystem::path& input, const FbxConvertOptions& options = {});

// Converts `input` into the binary glTF `output` (written only when the
// whole conversion succeeds and the result passes the runtime's validation).
[[nodiscard]] std::expected<FbxReport, core::Error>
convert_fbx(const std::filesystem::path& input, const std::filesystem::path& output,
            const FbxConvertOptions& options = {});

// The report as JSON (quat-cook --fbx-report, the importer).
[[nodiscard]] std::string fbx_report_json(const FbxReport& report);

} // namespace engine::cook
