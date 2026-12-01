#pragma once

// Terrain layer texture sets (R26.2, issue #295): what a material layer's
// `texture` names, and where its files live.
//
// A layer names either
//   - a built-in set (texture_set_names: "grass", "rock", ...), cooked from
//     the CC0 Poly Haven sources assets/terrain/layers.json lists into
//     <data root>/assets/terrain/sets/<set>/, or
//   - a project texture set: a folder under the project's assets/ written as
//     its project-relative path ("assets/imported/ambientcg/rock023"). It
//     holds the source maps (albedo, normal, and any of ARM / roughness /
//     ambient occlusion / height) as PNG or JPEG, an optional
//     terrain_set.json (cook size, albedo calibration, normal convention,
//     map file names), and, once `quat-cook --terrain-set <folder>` has run,
//     the cooked albedo.ktx2 / normal.ktx2 / packed.ktx2 next to them.
//     LICENSE.md and provenance.json ship with it (the layout quat-mcp's
//     asset_import writes for a texture).
//
// Map files are found by the names asset sites give them (Poly Haven
// `rock_face_03_diff_1k.jpg`, `_nor_gl_`, `_arm_`, `_disp_`; ambientCG
// `Rock023_1K-JPG_Color.jpg`, `_NormalGL`, `_Roughness`,
// `_AmbientOcclusion`, `_Displacement`), or named explicitly in
// terrain_set.json. Everything in a project folder is untrusted: names are
// validated, files size-capped, and every error names the set and the map.

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::terrain {

// The cooked files of every set (built-in or project), in its folder.
inline constexpr std::array<std::string_view, 3> texture_set_cooked_files = {
    "albedo.ktx2", "normal.ktx2", "packed.ktx2"};
// Optional settings of a project set, in its folder.
inline constexpr std::string_view texture_set_config_file = "terrain_set.json";
// Where built-in sets are cooked, under a data root.
inline constexpr std::string_view builtin_texture_sets_dir = "assets/terrain/sets";
// Longest project set path, in bytes.
inline constexpr std::size_t max_texture_set_path = 160;
// Caps on a project set's files (a 4K 16-bit PNG is ~100 MB).
inline constexpr std::uintmax_t max_texture_set_source_bytes = 256ULL << 20;
inline constexpr std::uintmax_t max_texture_set_config_bytes = 64ULL << 10;
// Cooked size range of a project set (built-ins cook at 1024; every set a
// material uses must share one size to share the texture arrays).
inline constexpr std::uint32_t min_texture_set_size = 64;
inline constexpr std::uint32_t max_texture_set_size = 4096;
inline constexpr std::uint32_t default_texture_set_size = 1024;

[[nodiscard]] bool is_builtin_texture_set(std::string_view name);

// True when `name` has the shape of a project set path (it contains '/');
// validate_texture_set_name says whether it is a valid one.
[[nodiscard]] bool is_project_texture_set(std::string_view name);

// A built-in name, or a valid project set path: relative, under assets/,
// at most max_texture_set_path bytes of [A-Za-z0-9_.-] components, no
// '.' / '..' / empty components. The error says what is wrong and lists the
// built-in names.
[[nodiscard]] std::expected<void, core::Error> validate_texture_set_name(std::string_view name);

// The set's folder relative to the root it lives under: the built-in
// assets/terrain/sets/<name>, or the project path itself.
[[nodiscard]] std::filesystem::path texture_set_folder(std::string_view name);

// A project set's sources, as the cook takes them.
struct TextureSetSources {
    std::filesystem::path albedo;    // required
    std::filesystem::path normal;    // required
    bool                  normal_opengl = true;
    std::filesystem::path arm;       // optional: R occlusion, G roughness, B metallic
    std::filesystem::path roughness; // optional
    std::filesystem::path occlusion; // optional
    std::filesystem::path height;    // optional
    // terrain_set.json
    std::uint32_t size = default_texture_set_size;
    float         albedo_luminance = 0.0F; // 0: no calibration
    float         max_saturation = 1.0F;
    // Files that decide the cooked output (sources + terrain_set.json).
    std::vector<std::filesystem::path> inputs;
};

// Reads `folder`'s terrain_set.json (if any) and finds its maps. `label` is
// the set's name in errors ("terrain set 'assets/x': no normal map ...").
[[nodiscard]] std::expected<TextureSetSources, core::Error>
find_texture_set_sources(const std::filesystem::path& folder, std::string_view label);

enum class TextureSetState : std::uint8_t {
    missing,  // no such folder
    uncooked, // sources only (or some cooked files missing)
    stale,    // a source or terrain_set.json is newer than the cooked files
    cooked,
};
[[nodiscard]] std::string_view to_string(TextureSetState state);

// The cooked state of the set in `folder` (file times only; reads no image).
[[nodiscard]] TextureSetState texture_set_state(const std::filesystem::path& folder);

// Project sets under <project_root>/assets: folders holding a
// terrain_set.json or the cooked files, as project-relative paths, sorted.
// Hidden folders and the built-in sets folder are skipped; at most `limit`.
[[nodiscard]] std::vector<std::string> find_project_texture_sets(
    const std::filesystem::path& project_root, std::size_t limit = 256);

} // namespace engine::terrain
