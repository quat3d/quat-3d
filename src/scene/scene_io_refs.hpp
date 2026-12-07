#pragma once

// scene_io's view of a scene file's entities before anything touches a
// scene (private to src/scene): the validated entity list and the glTF
// references it holds, confined to the project (#363). No GPU, no ECS, so the
// per-entity rules are tested on the CPU.

#include <cstddef>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "engine/core/error.hpp"

namespace engine::scene::scene_io_detail {

inline constexpr int k_scene_version = 3; // 3: assets are {guid, path} references (E2.3)

// A glTF- or code-instanced mesh: AssetManager keys plus provenance.
struct MeshRef {
    std::string mesh_key;
    std::string material_key;
    std::string gltf;
    int         node = -1; // glTF node that instanced the mesh (absent in older files)
};

// The glTF node an entity was spawned from (absent in files saved before
// #302, whose animators sit on skinned primitives).
struct ModelRef {
    std::string gltf;
    int         node = -1; // -1: the group entity of a model with several roots
    bool        model_root = false;
};

// Validated view of one file entity.
struct FileEntity {
    std::string             name;
    int                     parent = -1;
    std::optional<MeshRef>  mesh;
    std::optional<ModelRef> model;
    const nlohmann::json*   object = nullptr; // points into the parsed document
};

// The file's entities (name, parent, mesh, model_node decoded leniently).
[[nodiscard]] std::expected<std::vector<FileEntity>, core::Error>
read_entities(const nlohmann::json& root);

// "entities[3] 'Crate'": how load warnings name an entity.
[[nodiscard]] std::string entity_label(std::size_t i, const FileEntity& fe);

// The AssetManager key prefix of a glTF a scene names: the path as written
// (GltfLoader::instantiate's keying of a path), so the cache keys match the
// file's mesh_key / material_key and ModelNode provenance.
[[nodiscard]] std::string gltf_key(const std::string& written);

// Resolves every glTF reference of the entities under `root`
// (core::resolve_project_path). A reference that escapes the project is
// dropped from its entity, which then loads without that mesh / model node,
// with one warning per field naming the entity and the field (printed, and
// appended to `warnings` when given). Returns the glTF files to instantiate:
// written path -> confined absolute path.
[[nodiscard]] std::map<std::string, std::filesystem::path>
confine_gltf_references(std::vector<FileEntity>& entities, const std::filesystem::path& root,
                        const std::filesystem::path& file, std::vector<std::string>* warnings);

// The glTF `written` could not be loaded (`why`: e.g. one of its own buffer
// or image URIs escapes the project): every entity referencing it loses that
// mesh / model node, with a warning per field as above. The rest of the scene
// loads.
void drop_gltf_references(std::vector<FileEntity>& entities, const std::string& written,
                          const std::string& why, const std::filesystem::path& file,
                          std::vector<std::string>* warnings);

} // namespace engine::scene::scene_io_detail
