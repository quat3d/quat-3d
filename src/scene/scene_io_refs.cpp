#include "scene/scene_io_refs.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>
#include <utility>

#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/asset_refs.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::scene_io_detail {

namespace {

using nlohmann::json;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// One refused reference: printed and collected.
void warn(std::vector<std::string>* warnings, const std::filesystem::path& file, std::size_t i,
          const FileEntity& fe, const char* field, const std::string& written,
          const std::string& why, const char* loses) {
    const std::string what = "load_scene: '" + core::path_to_utf8(file) + "': " +
                             entity_label(i, fe) + " " + field + ": '" + written + "': " + why +
                             "; the entity loads without its " + loses;
    std::fprintf(stderr, "[scene] %s\n", what.c_str());
    if (warnings != nullptr) warnings->push_back(what);
}

// A scene saved before its glTF moved keeps its mesh and material keys under the
// old path ("<old>#mesh0..."); the glTF is instantiated, and so cached, under
// the key of its current path (the reference resolved by GUID), so the keys
// follow it. A key without a '#' part is a code-made mesh and stays.
void follow_moved_gltf(MeshRef& ref) {
    if (ref.gltf.empty()) return;
    const std::string now = gltf_key(ref.gltf);
    for (std::string* key : {&ref.mesh_key, &ref.material_key}) {
        const std::size_t hash = key->find('#');
        if (hash == std::string::npos || hash == 0 || key->compare(0, hash, now) == 0) continue;
        key->replace(0, hash, now);
    }
}

} // namespace

std::expected<std::vector<FileEntity>, core::Error> read_entities(const json& root) {
    core::JsonFields top(root, "scene", /*strict=*/false);
    int version = 1;
    top.integer("version", version, 1, 1000);
    const json* list = top.raw("entities");
    if (auto ok = top.finish(); !ok) return std::unexpected(ok.error());
    if (version > k_scene_version) {
        std::fprintf(stderr, "[scene] file version %d is newer than %d; loading what is known\n",
                     version, k_scene_version);
    }
    if (list == nullptr || !list->is_array()) return fail("scene: missing \"entities\" array");

    std::vector<FileEntity> out;
    out.reserve(list->size());
    for (std::size_t i = 0; i < list->size(); ++i) {
        const json& je = (*list)[i];
        const std::string where = "entities[" + std::to_string(i) + "]";
        set_asset_ref_owner(where);
        core::JsonFields f(je, where, /*strict=*/false);
        FileEntity fe;
        fe.object = &je;
        f.string("name", fe.name, 1024);
        f.integer("parent", fe.parent, -1, static_cast<std::int64_t>(list->size()) - 1);
        if (const json* m = f.raw("mesh")) {
            core::JsonFields mf(*m, where + ".mesh", /*strict=*/false);
            MeshRef ref;
            mf.string("mesh_key", ref.mesh_key, 4096).string("material_key", ref.material_key, 4096);
            detail::asset_ref_field(mf, "gltf", ref.gltf, 4096, "mesh.gltf");
            mf.integer("node", ref.node, -1, std::numeric_limits<int>::max());
            if (auto ok = mf.finish(); !ok) return std::unexpected(ok.error());
            follow_moved_gltf(ref);
            fe.mesh = std::move(ref);
        }
        if (const json* mn = f.raw("model_node")) {
            core::JsonFields nf(*mn, where + ".model_node", /*strict=*/false);
            ModelRef ref;
            detail::asset_ref_field(nf, "gltf", ref.gltf, 4096, "model_node.gltf");
            nf.integer("node", ref.node, -1, std::numeric_limits<int>::max());
            nf.boolean("model_root", ref.model_root);
            if (auto ok = nf.finish(); !ok) return std::unexpected(ok.error());
            if (!ref.gltf.empty()) fe.model = std::move(ref);
        }
        if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
        if (fe.parent == static_cast<int>(i)) return fail(where + ".parent: an entity cannot parent itself");
        out.push_back(std::move(fe));
    }
    return out;
}

std::string entity_label(std::size_t i, const FileEntity& fe) {
    std::string out = "entities[" + std::to_string(i) + "]";
    if (!fe.name.empty()) out += " '" + fe.name.substr(0, 64) + "'";
    return out;
}

std::string gltf_key(const std::string& written) {
    return core::path_to_generic_utf8(core::path_from_utf8(written));
}

std::map<std::string, std::filesystem::path>
confine_gltf_references(std::vector<FileEntity>& entities, const std::filesystem::path& root,
                        const std::filesystem::path& file, std::vector<std::string>* warnings) {
    std::map<std::string, std::filesystem::path> files;
    const auto confine = [&](std::size_t i, const FileEntity& fe, const std::string& written,
                             const char* field, const char* loses) {
        if (files.contains(written)) return true;
        auto resolved = core::resolve_project_path(root, written);
        if (resolved) {
            files.emplace(written, std::move(resolved->absolute));
            return true;
        }
        warn(warnings, file, i, fe, field, written, resolved.error().message, loses);
        return false;
    };
    for (std::size_t i = 0; i < entities.size(); ++i) {
        FileEntity& fe = entities[i];
        if (fe.mesh && !fe.mesh->gltf.empty() &&
            !confine(i, fe, fe.mesh->gltf, "mesh.gltf", "mesh")) {
            fe.mesh.reset();
        }
        if (fe.model && !confine(i, fe, fe.model->gltf, "model_node.gltf", "model node")) {
            fe.model.reset();
        }
    }
    return files;
}

void drop_gltf_references(std::vector<FileEntity>& entities, const std::string& written,
                          const std::string& why, const std::filesystem::path& file,
                          std::vector<std::string>* warnings) {
    for (std::size_t i = 0; i < entities.size(); ++i) {
        FileEntity& fe = entities[i];
        if (fe.mesh && fe.mesh->gltf == written) {
            warn(warnings, file, i, fe, "mesh.gltf", written, why, "mesh");
            fe.mesh.reset();
        }
        if (fe.model && fe.model->gltf == written) {
            warn(warnings, file, i, fe, "model_node.gltf", written, why, "model node");
            fe.model.reset();
        }
    }
}

} // namespace engine::scene::scene_io_detail
