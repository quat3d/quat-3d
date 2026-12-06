#pragma once

// Asset manifests (#667): `assets.json` files such as
// assets/showcase/cinematic/assets.json list assets a scene needs that are
// not committed (CC0 Poly Haven models, textures and HDRIs), each with the
// command that fetches them (the manifest's `fetch` field). A scene that
// references a file such a manifest produces, on a checkout that never ran
// the fetch, loads with that asset missing and draws only what is
// procedural. This module finds those references and says which files are
// missing and how to get them.
//
// Where a manifest's assets land (scripts/fetch-polyhaven.py):
//   model    assets/meshes/polyhaven/<id>/...
//   texture  assets/textures/polyhaven/<id>/...
//   hdri     assets/hdri/polyhaven/<id>/...
//   a texture's `terrain_layer` {"set": s}: assets/terrain/sets/<s>/...
// A scene file that names a file under one of those folders ties the scene
// to the manifest. Nothing here touches the GPU; the manifest is untrusted
// data and is read through core::JsonFields.

#include <cstddef>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {

struct ManifestAsset {
    std::string id;
    // Project-relative folders the asset's files land in (with a trailing '/').
    std::vector<std::string> folders;
};

struct AssetManifest {
    std::string                manifest; // project-relative path of the assets.json
    std::string                fetch;    // the command that fetches its assets
    std::vector<ManifestAsset> assets;
};

// Reads the manifest at project-relative `relative` (confined to the root).
[[nodiscard]] std::expected<AssetManifest, core::Error>
read_asset_manifest(const std::filesystem::path& project_root, const std::string& relative);

// Every readable `assets.json` under `<root>/assets` (at most k_max_manifests;
// unreadable ones are skipped).
inline constexpr std::size_t k_max_manifests = 64;
[[nodiscard]] std::vector<AssetManifest> find_asset_manifests(const std::filesystem::path& project_root);

// A file a scene names that a manifest produces.
struct ManifestRef {
    std::string manifest; // the assets.json
    std::string fetch;    // its fetch command
    std::string asset_id;
    std::string path;     // as the scene wrote it (project-relative, '/'-separated)
};

// The strings of a scene document that look like project asset paths
// (`assets/...`), in file order, without repeats.
[[nodiscard]] std::vector<std::string> scene_asset_paths(const nlohmann::json& scene_document);

// The paths among `paths` that lie in a folder of one of `manifests`.
[[nodiscard]] std::vector<ManifestRef> manifest_refs(std::span<const AssetManifest> manifests,
                                                     std::span<const std::string> paths);

// The refs whose file does not exist under `project_root` (or lies outside it).
[[nodiscard]] std::vector<ManifestRef> missing_refs(const std::filesystem::path& project_root,
                                                    std::span<const ManifestRef> refs);

// One message per manifest with missing files, naming the manifest, the
// missing assets and the fetch command (for logs and the banner).
[[nodiscard]] std::vector<std::string> describe_missing(std::span<const ManifestRef> missing);

} // namespace engine::scene
