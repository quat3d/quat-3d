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
// Map files are found by the role word at the end of their name, the way
// asset sites name them (Poly Haven
// `rock_face_03_diff_1k.jpg`, `_nor_gl_`, `_arm_`, `_disp_`; ambientCG
// `Rock023_1K-JPG_Color.jpg`, `_NormalGL`, `_Roughness`,
// `_AmbientOcclusion`, `_Displacement`), or named explicitly in
// terrain_set.json. Everything in a project folder is untrusted: names are
// validated, files size-capped, map files may not be links out of the
// folder, and every error names the set and the map.

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/error.hpp"

namespace engine::core {
struct ConfinedRoot;
} // namespace engine::core

namespace engine::terrain {

// The cooked files of every set (built-in or project), in its folder.
inline constexpr std::array<std::string_view, 3> texture_set_cooked_files = {
    "albedo.ktx2", "normal.ktx2", "packed.ktx2"};
// Optional settings of a project set, in its folder.
inline constexpr std::string_view texture_set_config_file = "terrain_set.json";
// A project set's cook record, written next to its cooked files by
// `quat-cook --terrain-set`: the cook version, the settings and every input's
// name, size and time (texture_set_stamp). Built-in sets have a cook-stamp
// of their own (scripts/fetch-polyhaven.py); neither ships in packages.
inline constexpr std::string_view texture_set_stamp_file = "cook-stamp";
// Version of the terrain layer cook's output: bumped with any change to what
// it writes (algorithms, calibration maths, layouts), so stamps that record
// it re-cook stale sets (engine/cook/terrain_layer.hpp re-exports it).
// 2: albedo calibration; colour resampled and calibrated in linear light.
inline constexpr int terrain_layer_cook_version = 2;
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
// A map is classified by the role word at the end of its stem, after any
// resolution / format / number words ("rock_face_03_nor_gl_1k" -> normal,
// "Rock023_1K-JPG_Color" -> albedo), so words of the asset's own name
// ("rough_concrete_diff_1k") do not count. Poly Haven's combined
// `_rough_ao_` map is not used; roughness and AO maps are not used when an
// ARM map is present (unless terrain_set.json names them).
[[nodiscard]] std::expected<TextureSetSources, core::Error>
find_texture_set_sources(const std::filesystem::path& folder, std::string_view label);
// The same for the set at `set` (its folder is `set.base` under `set.root`).
// terrain_set.json is read through the confined walk (core/confined_file.hpp),
// which reaches the folder without following links: use this overload for
// folders an untrusted request names (#434). The image listing goes by path
// (#431); the images themselves are read by the cook or through the walk.
[[nodiscard]] std::expected<TextureSetSources, core::Error>
find_texture_set_sources(const core::ConfinedRoot& set, std::string_view label);

// The cook record of `sources` (texture_set_stamp_file's contents).
[[nodiscard]] std::string texture_set_stamp(const TextureSetSources& sources);

// Writes texture_set_stamp(sources) into `folder` (replacing, never writing
// through, a link).
[[nodiscard]] std::expected<void, core::Error>
write_texture_set_stamp(const std::filesystem::path& folder, const TextureSetSources& sources);

// True when `folder` holds all three cooked files. The runtime and quat-pack
// both use it to choose between a game's copy of a built-in set and the
// engine's.
[[nodiscard]] bool has_cooked_texture_set(const std::filesystem::path& folder);

enum class TextureSetState : std::uint8_t {
    missing,  // no such folder
    uncooked, // sources only (or some cooked files missing)
    stale,    // cooked, but not from the current sources / settings / cook version
    cooked,
};
[[nodiscard]] std::string_view to_string(TextureSetState state);

// The cooked state of the set in `folder`. A folder with source images is
// cooked when its cook-stamp matches texture_set_stamp of its current
// sources; one without (a built-in or packaged set, or a project set whose
// images are not checked in, terrain_set.json or not) is cooked when all
// three cooked files exist. Reads no image.
[[nodiscard]] TextureSetState texture_set_state(const std::filesystem::path& folder);
// The same for the set at `set`. terrain_set.json and the cook-stamp are read
// through the confined walk (#434); the folder checks (does it exist, are
// the cooked files there, which images does it hold) still go by path
// (#431). So the state is advisory: a set whose folder is a link out of the
// project can read `cooked` here and then fail where its files are read,
// which is through the walk.
[[nodiscard]] TextureSetState texture_set_state(const core::ConfinedRoot& set);

// Project sets under <project_root>/assets: folders holding a
// terrain_set.json, the cooked files, or images named like an albedo and a
// normal map (a fresh asset_import), as project-relative paths, sorted.
// Hidden folders and the built-in sets folder are skipped; at most `limit`.
[[nodiscard]] std::vector<std::string> find_project_texture_sets(
    const std::filesystem::path& project_root, std::size_t limit = 256);

} // namespace engine::terrain
