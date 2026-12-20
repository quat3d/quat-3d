#pragma once

// AssetKind — what a project file is, from its extension (issue #278). The
// one table shared by the editor's asset browser (icons, labels) and the
// remote `asset.list` method (filters), so both agree on what a texture or
// an audio clip is. Content checks that an extension cannot answer (is this
// .json a scene? does this glTF carry animations?) are made by the caller.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

namespace engine::asset {

enum class AssetKind : std::uint8_t {
    other,     // anything else
    model,     // .gltf / .glb
    animation, // a glTF that carries animations and no meshes (content check)
    texture,   // .png / .jpg / .jpeg / .ktx2 / .exr
    hdri,      // .hdr (Radiance): environment lighting
    audio,     // .wav / .flac / .mp3 / .ogg
    scene,     // a .json scene file (content check; see data)
    data,      // .json that is not a scene (action maps, behaviour trees, ...)
    shader,    // .slang
    script,    // .lua
    lut,       // .cube colour grading LUT
    font,      // .ttf / .otf
    text,      // .txt / .md
    map,       // .rtsmap (RTS map for sim_world.map)
    prefab,    // *.prefab.json (E3: a prefab or a variant; the name decides, not the content)
};

// By extension, case-insensitive (`.prefab.json` is a prefab). .json is `data` and glTF is `model` until a
// content check says otherwise.
[[nodiscard]] AssetKind asset_kind_from_extension(const std::filesystem::path& path);

// "model", "texture", ... (the names asset.list uses).
[[nodiscard]] std::string_view asset_kind_name(AssetKind kind);
[[nodiscard]] std::optional<AssetKind> asset_kind_from_name(std::string_view name);

// Every kind, in declaration order.
[[nodiscard]] std::array<AssetKind, 15> asset_kinds();

// The project folders that hold assets: the asset browser's top level and
// asset.list's default search roots.
inline constexpr std::array<std::string_view, 3> k_asset_roots = {"assets", "sample-assets", "scenes"};

} // namespace engine::asset
