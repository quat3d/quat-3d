#pragma once

// Bounded content checks for asset.list (issue #278, review of #286): they
// run on the frame thread (remote handlers do), so they read at most a
// prefix of each file and parse it with a SAX handler that stops as soon as
// the answer is known — never a full DOM of a large scene or glTF. Also the
// path glob asset.list filters with.

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string_view>

namespace engine::remote::world {

// Bytes of a file a content check reads at most.
inline constexpr std::size_t k_sniff_prefix_bytes = std::size_t{1} << 20;

// Files are opened through core::open_confined (#385): `relative` (generic,
// project-relative) is walked from `root`, never re-opened by a checked path.
//
// Whether the JSON document at `relative` is a scene file (a top-level object
// with an `entities` array), from at most `max_bytes` of it. nullopt when the
// prefix does not settle it (or the file cannot be read). `bytes_read` gets
// the bytes read from the file.
[[nodiscard]] std::optional<bool> sniff_scene_json(const std::filesystem::path& root, std::string_view relative,
                                                   std::size_t max_bytes, std::size_t& bytes_read);

// Top-level `meshes` / `animations` array sizes of a glTF (.gltf JSON, or a
// .glb's JSON chunk), from at most `max_bytes` of JSON. nullopt when the
// prefix does not settle both counts, or the file is not glTF.
struct GltfCounts {
    std::size_t meshes = 0;
    std::size_t animations = 0;
};
[[nodiscard]] std::optional<GltfCounts> sniff_gltf(const std::filesystem::path& root, std::string_view relative,
                                                   std::size_t max_bytes, std::size_t& bytes_read);

// `*` and `?` match within one path segment, `**` across segments, and
// `**/` also matches no folder at all (`assets/**/x.png` matches
// `assets/x.png`), as in gitignore and bash globstar.
[[nodiscard]] bool glob_match(std::string_view pattern, std::string_view text);

} // namespace engine::remote::world
