#pragma once

// The external files a scene file names (ROADMAP P4: the packager ships only
// what a game uses). Entities are decoded exactly as load_scene decodes them
// — the same entity reader rules and the component codec, into a scratch
// registry, no GPU — and the typed components are asked for their files:
// A reference may be a path, "guid:<hex>" or {guid, path} (scene format 3,
// engine/scene/asset_refs.hpp); it resolves against the asset database in
// scope (ScopedAssetRefs, else the default one).
//   mesh.gltf                  the glTF a mesh was instanced from
//   instanced_mesh.gltf        the model of an instanced mesh
//   audio_source.clip          a sound clip
//   script.path                a Lua script (G7; relative to assets/scripts/)
//   terrain material layers    a terrain texture set (#187): a built-in name
//                              or a project folder (terrain/texture_set.hpp),
//                              once per terrain entity
// Paths are reported resolved (project-relative or absolute); confining
// them is the caller's job.

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {

enum class SceneRefKind : std::uint8_t { model, audio, script, terrain_set, map };

[[nodiscard]] std::string_view to_string(SceneRefKind kind);

struct SceneReference {
    SceneRefKind kind = SceneRefKind::model;
    std::string  path;  // the asset's current path (as written when nothing resolved it)
    std::string  where; // e.g. "entities[3] 'Player' audio_source.clip"
    // ROADMAP E2.3: the asset's GUID (32 hex digits) when the file named one or
    // the asset database knows the path; empty otherwise. `state` is how the
    // reference resolved: "ok", "stale_hint" (the path written was out of date)
    // or "missing" (no asset has that GUID). Without a database attached a
    // reference is its written path, with no GUID and state "ok".
    std::string  guid{};
    std::string  state = "ok";
};

// References of a parsed scene document, in file order (duplicates kept: the
// caller dedupes, and `where` says who referenced what).
[[nodiscard]] std::expected<std::vector<SceneReference>, core::Error>
scene_references(const nlohmann::json& root);

// Reads, parses and scans a scene file. The error names the file.
[[nodiscard]] std::expected<std::vector<SceneReference>, core::Error>
scene_file_references(const std::filesystem::path& path);

// True when `doc` has the shape of a scene file (an object with an
// "entities" array) — how content roots tell scenes from other JSON.
[[nodiscard]] bool is_scene_document(const nlohmann::json& doc);

} // namespace engine::scene
