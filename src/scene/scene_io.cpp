#include "engine/scene/scene_io.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/renderer/render_settings.hpp"
#include "engine/scene/asset_manifest.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "engine/scene/asset_refs.hpp"
#include "engine/scene/audio_mix.hpp"
#include "engine/scene/physics_settings.hpp"
#include "engine/scene/render_settings_json.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"
#include "scene/component_json_internal.hpp"
#include "scene/scene_io_refs.hpp"

namespace engine::scene {

namespace {

// Scene files read from a project (#385); far above any real scene.
constexpr std::uint64_t k_max_scene_file_bytes = std::uint64_t{1} << 30;

// `path` relative to `root` when it is spelled inside it (the root as given,
// or resolved: a root reached through a symlink), deciding lexically: the
// path itself is never resolved. Resolving it would report "outside" exactly
// when a directory on it was swapped for a link out, and the caller would
// then fall back to opening it by path (#432 review). Empty: outside.
[[nodiscard]] std::string project_relative(const std::filesystem::path& root,
                                           const std::filesystem::path& path) {
    if (root.empty()) return {};
    std::filesystem::path rel = core::relative_inside(root, path);
    if (rel.empty()) {
        std::error_code ec;
        const std::filesystem::path canon_root = std::filesystem::weakly_canonical(root, ec);
        if (!ec) rel = core::relative_inside(canon_root, path);
    }
    return rel.empty() ? std::string() : core::path_to_generic_utf8(rel);
}

using nlohmann::json;

using scene_io_detail::confine_gltf_references;
using scene_io_detail::drop_gltf_references;
using scene_io_detail::FileEntity;
using scene_io_detail::gltf_key;
using scene_io_detail::k_scene_version;
using scene_io_detail::read_entities;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// Scene-file defaults for component fields newer than the files they may be
// missing from. The codec's defaults describe a newly created component; a
// field absent from a file means "whatever the build that saved it did", so
// the file loads exactly as before:
//   terrain.erosion — files predating R10.2 eroded with droplets (new
//                     terrains default to the GPU-capable grid model);
//   terrain.gpu     — off unless the file says so: GPU synthesis matches the
//                     CPU generator to float rounding, not bit for bit.
[[nodiscard]] json with_file_defaults(std::string_view key, const json& value) {
    if (key != "terrain" || !value.is_object()) return value;
    json patched = value;
    if (!patched.contains("erosion")) patched["erosion"] = "droplets";
    if (!patched.contains("gpu")) patched["gpu"] = false;
    return patched;
}

// Entity-level keys handled by scene_io itself; every other key is a
// component decoded by the shared codec.
[[nodiscard]] bool is_entity_key(std::string_view key) {
    return key == "name" || key == "parent" || key == "mesh" || key == "model_node";
}

// Harvest key for a glTF-instanced primitive's skin: the mesh key alone is
// shared by every node instancing the mesh (audit C12).
[[nodiscard]] std::string skin_key(const std::string& mesh_key, int node) {
    return mesh_key + "@node" + std::to_string(node);
}

[[nodiscard]] std::string node_key(const std::string& gltf, int node) {
    return gltf + "@node" + std::to_string(node);
}

} // namespace

std::expected<void, core::Error> save_scene(const Scene& scene, const std::filesystem::path& path,
                                            const renderer::RenderSettings* render_settings,
                                            const SceneEnvironment* environment,
                                            const std::filesystem::path& project_root) {
    const entt::registry& r = scene.registry();
    // Format 3: assets are written as {guid, path} (path is the hint, always the
    // current one), so a rename or move later costs no scene edit.
    const ScopedAssetRefs write_refs(nullptr, /*write_refs=*/true);

    // Stable index per live entity (file order). Parent links become indices.
    std::vector<entt::entity> order;
    std::unordered_map<entt::entity, int> index_of;
    for (const entt::entity e : r.view<entt::entity>()) {
        index_of.emplace(e, static_cast<int>(order.size()));
        order.push_back(e);
    }

    json entities = json::array();
    for (const entt::entity e : order) {
        // Components via the shared codec (exact matrix for the transform),
        // plus the entity-level name / parent / mesh provenance.
        json je = encode_components(r, e, {.transform_as_matrix = true, .include_read_only = false});
        if (const auto* name = r.try_get<Name>(e)) je["name"] = name->value;
        int parent = -1;
        if (const auto* p = r.try_get<Parent>(e);
            p != nullptr && p->entity != entt::null && index_of.contains(p->entity)) {
            parent = index_of.at(p->entity);
        }
        je["parent"] = parent;
        // A joint's target is another entity: stored as its file index, like
        // parents (null for the world, or a target that no longer exists).
        if (const auto* j = r.try_get<Joint>(e); j != nullptr && je.contains("joint")) {
            const auto t = index_of.find(j->target);
            je["joint"]["target"] = t != index_of.end() ? json(t->second) : json(nullptr);
            je["joint"].erase("active"); // runtime state
        }
        // Primitives rebuild their own mesh; only glTF/code meshes need keys.
        if (const auto* src = r.try_get<MeshSource>(e); src != nullptr && !r.all_of<Primitive>(e)) {
            je["mesh"] = {{"mesh_key", src->mesh_key},
                          {"material_key", src->material_key},
                          {"gltf", detail::asset_ref_json(src->gltf_path)}};
            if (src->gltf_node >= 0) je["mesh"]["node"] = src->gltf_node;
        }
        // Spawned glTF nodes: what animation re-binds to on load.
        if (const auto* mn = r.try_get<ModelNode>(e); mn != nullptr && !mn->gltf.empty()) {
            je["model_node"] = {{"gltf", detail::asset_ref_json(mn->gltf)}, {"node", mn->node}};
            if (mn->model_root) je["model_node"]["model_root"] = true;
        }
        entities.push_back(std::move(je));
    }

    json root;
    root["version"] = k_scene_version;
    root["entities"] = std::move(entities);
    if (render_settings != nullptr) {
        json block = encode_render_settings(*render_settings);
        block["version"] = k_render_settings_version;
        root["render_settings"] = std::move(block);
    }
    {
        json block = encode_physics_settings(physics_settings(r));
        block["version"] = k_physics_settings_version;
        root["physics_settings"] = std::move(block);
    }
    // A14.3: only a mix that differs from the default (unity, unmuted).
    if (const auto* mix = r.ctx().find<AudioMix>(); mix != nullptr && *mix != AudioMix{}) {
        json block = encode_audio_mix(*mix);
        block["version"] = k_audio_mix_version;
        root["audio_mix"] = std::move(block);
    }
    if (environment != nullptr && !environment->hdri.empty()) {
        root["environment"] = {{"hdri", detail::asset_ref_json(environment->hdri)}};
    }

    // A file spelled inside the project is only ever written by the confined
    // walk; its error is final (fail closed).
    if (const std::string rel = project_relative(project_root, path); !rel.empty()) {
        // Replace (not throw on) invalid UTF-8: names from glTF files are untrusted.
        const std::string text = root.dump(2, ' ', false, json::error_handler_t::replace);
        auto ok = core::write_confined(
            project_root, rel,
            std::span<const std::byte>(reinterpret_cast<const std::byte*>(text.data()), text.size()));
        if (!ok) {
            return fail("save_scene: cannot write '" + core::path_to_utf8(path) + "': " + ok.error().message);
        }
        return {};
    }
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path);
    if (!out) return fail("save_scene: cannot open '" + core::path_to_utf8(path) + "' for writing");
    // Replace (not throw on) invalid UTF-8: names from glTF files are untrusted.
    out << root.dump(2, ' ', false, json::error_handler_t::replace);
    out.close(); // flush now, so a failed flush is reported, not lost in the destructor
    if (!out.good()) return fail("save_scene: write failed for '" + core::path_to_utf8(path) + "'");
    return {};
}

std::expected<void, core::Error>
load_scene(Scene& scene, const std::filesystem::path& path, rhi::GpuAllocator& allocator,
           const rhi::TransferContext& transfer, asset::AssetManager& assets,
           const SceneLoadOptions& options) {
    if (options.project_root.empty()) {
        return fail("load_scene: '" + core::path_to_utf8(path) + "': no project root given");
    }
    renderer::RenderSettings* const render_settings = options.render_settings;
    SceneEnvironment* const environment = options.environment;
    // Loading replaces the scene: readers re-read it (A11.2).
    if (auto* log = change_log(scene.registry())) log->scene_loaded();
    std::string text;
    // A file spelled inside the project is only ever read by the confined
    // walk; its error is final (fail closed). Only a file outside it (an
    // operator's choice) is read by path.
    if (const std::string rel = project_relative(options.project_root, path); !rel.empty()) {
        auto bytes = core::read_confined(options.project_root, rel, k_max_scene_file_bytes);
        if (!bytes) {
            return fail("load_scene: cannot read '" + core::path_to_utf8(path) + "': " + bytes.error().message);
        }
        text.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    } else {
        std::ifstream in(path, std::ios::binary);
        if (!in) return fail("load_scene: cannot open '" + core::path_to_utf8(path) + "'");
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const json root = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded()) return fail("load_scene: '" + core::path_to_utf8(path) + "' is not valid JSON");
    // References resolve against the asset database while the file decodes; stale
    // hints and missing assets become load warnings (once per asset).
    AssetRefReport asset_report;
    ScopedAssetRefs asset_refs(&asset_report, /*write_refs=*/false);
    auto file_entities = read_entities(root);
    if (!file_entities) {
        return fail("load_scene: '" + core::path_to_utf8(path) + "': " + file_entities.error().message);
    }
    // Render settings: decoded up front, applied only once the scene loaded.
    std::optional<renderer::RenderSettings> settings;
    if (render_settings != nullptr) {
        settings.emplace();
        if (const auto it = root.find("render_settings"); it != root.end() && !it->is_null()) {
            core::JsonFields block(*it, "render_settings", /*strict=*/false);
            int version = 1;
            block.integer("version", version, 1, 1000);
            if (auto ok = block.finish(); !ok) {
                return fail("load_scene: '" + core::path_to_utf8(path) + "': " + ok.error().message);
            }
            if (version > k_render_settings_version) {
                return fail("load_scene: '" + core::path_to_utf8(path) + "': render_settings version " +
                            std::to_string(version) + " is newer than this build reads (" +
                            std::to_string(k_render_settings_version) + ")");
            }
            if (auto ok = apply_render_settings_json(*settings, *it, /*strict=*/false); !ok) {
                return fail("load_scene: '" + core::path_to_utf8(path) + "': render_settings: " +
                            ok.error().message);
            }
        }
        settings->clouds.time_s = render_settings->clouds.time_s;
    }
    // Scene-level environment (R21): decoded up front like the settings.
    SceneEnvironment file_environment;
    if (const auto it = root.find("environment"); it != root.end() && !it->is_null()) {
        core::JsonFields block(*it, "environment", /*strict=*/false);
        detail::asset_ref_field(block, "hdri", file_environment.hdri, SceneEnvironment::k_max_path, "environment.hdri");
        if (auto ok = block.finish(); !ok) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': " + ok.error().message);
        }
    }

    // Physics settings (A10.1): optional, versioned, decoded leniently; files
    // without the block get the defaults.
    PhysicsSettings physics;
    if (const auto it = root.find("physics_settings"); it != root.end() && !it->is_null()) {
        core::JsonFields block(*it, "physics_settings", /*strict=*/false);
        int version = 1;
        block.integer("version", version, 1, 1000);
        if (auto ok = block.finish(); !ok) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': " + ok.error().message);
        }
        if (version > k_physics_settings_version) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': physics_settings version " +
                        std::to_string(version) + " is newer than this build reads (" +
                        std::to_string(k_physics_settings_version) + ")");
        }
        if (auto ok = apply_physics_settings_json(physics, *it, /*strict=*/false); !ok) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': " + ok.error().message);
        }
    }

    // Audio mix (A14.3): optional, versioned, decoded leniently.
    std::optional<AudioMix> mix;
    if (const auto it = root.find("audio_mix"); it != root.end() && !it->is_null()) {
        core::JsonFields block(*it, "audio_mix", /*strict=*/false);
        int version = 1;
        block.integer("version", version, 1, 1000);
        if (auto ok = block.finish(); !ok) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': " + ok.error().message);
        }
        if (version > k_audio_mix_version) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': audio_mix version " +
                        std::to_string(version) + " is newer than this build reads (" +
                        std::to_string(k_audio_mix_version) + ")");
        }
        mix.emplace();
        if (auto ok = apply_audio_mix_json(*mix, *it, /*strict=*/false); !ok) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': " + ok.error().message);
        }
    }

    // Every glTF the file names must lie in the project (the file is
    // untrusted): a reference that does not loses its entity's mesh / model
    // node, with a warning naming the entity and the field.
    auto gltf_files = confine_gltf_references(*file_entities, options.project_root, path,
                                              options.warnings);

    // Pre-load every referenced glTF: instantiating into a scratch scene fills
    // the AssetManager cache with the exact keys the entities reference; the
    // scratch entities are discarded with the scratch scene.
    // The scene file does not persist SkinnedMesh/Animator (asset handles are
    // not serializable) or a node's rest pose; harvest them from the scratch
    // instantiation instead, skins keyed by (primitive mesh key, instancing
    // node) and nodes by (glTF, node), and re-attach below. root_transform is
    // entity-relative, so the copied value is valid wherever the saved entity
    // ended up. Files saved before the node was recorded fall back to the
    // first node instancing the mesh.
    struct SkinRef {
        SkinnedMesh skin;
    };
    struct NodeRef {
        ModelNode               node;
        std::optional<Animator> animator; // the model root's
    };
    std::unordered_map<std::string, SkinRef> skin_by_node;
    std::unordered_map<std::string, SkinRef> skin_by_mesh_key;
    std::unordered_map<std::string, NodeRef> node_by_key;
    std::unordered_map<std::string, Animator> model_animator; // per glTF
    std::unordered_map<std::string, MorphWeights> morph_by_node; // file defaults, keyed as skins
    for (const auto& [p, file] : gltf_files) {
        Scene scratch;
        if (auto roots = GltfLoader::instantiate(file, gltf_key(p), options.project_root,
                                                 allocator, transfer, assets, scratch);
            !roots) {
            // E.g. one of its own buffer / image URIs escapes the project:
            // only the entities that use this glTF lose it.
            drop_gltf_references(*file_entities, p,
                                 "the glTF failed to load: " + roots.error().message, path,
                                 options.warnings);
            continue;
        }
        for (auto [se, ssrc, sskin] :
             scratch.registry().view<MeshSource, SkinnedMesh>().each()) {
            SkinRef ref{sskin};
            ref.skin.joint_matrices.clear(); // rewritten by the animation system
            skin_by_node.emplace(skin_key(ssrc.mesh_key, ssrc.gltf_node), ref);
            skin_by_mesh_key.emplace(ssrc.mesh_key, std::move(ref));
        }
        for (auto [se, ssrc, smw] : scratch.registry().view<MeshSource, MorphWeights>().each()) {
            morph_by_node.emplace(skin_key(ssrc.mesh_key, ssrc.gltf_node), smw);
        }
        for (auto [se, smn] : scratch.registry().view<ModelNode>().each()) {
            NodeRef ref{smn, std::nullopt};
            if (const auto* sanim = scratch.registry().try_get<Animator>(se)) {
                ref.animator = *sanim;
                model_animator.emplace(smn.gltf, *sanim);
            }
            node_by_key.emplace(node_key(smn.gltf, smn.node), std::move(ref));
        }
    }

    // Build into a staging scene; the live scene is replaced only once the
    // whole file decoded, so a bad file leaves the current scene intact.
    Scene staging;
    entt::registry& r = staging.registry();
    physics_settings_mut(r) = physics;
    if (mix) audio_mix_mut(r) = *mix;
    std::vector<entt::entity> created;
    created.reserve(file_entities->size());
    for (std::size_t i = 0; i < file_entities->size(); ++i) {
        const FileEntity& fe = (*file_entities)[i];
        const entt::entity e = staging.create_entity(fe.name);
        created.push_back(e);
        asset_refs.set_owner(entity_label(i, fe));
        for (const auto& [key, value] : fe.object->items()) {
            // Animator settings apply after the glTF re-attaches the Animator;
            // joints once every entity (their target) exists.
            if (is_entity_key(key) || key == "animator" || key == "joint") continue;
            if (find_component_info(key) == nullptr) {
                std::fprintf(stderr, "[scene] entities[%zu]: ignoring unknown key '%s'\n", i,
                             key.c_str());
                continue;
            }
            if (auto ok = apply_component(r, e, key, with_file_defaults(key, value),
                                          /*strict=*/false);
                !ok) {
                return fail("load_scene: '" + core::path_to_utf8(path) + "': entities[" + std::to_string(i) +
                            "]: " + ok.error().message);
            }
        }
        if (auto* t = r.try_get<Terrain>(e)) t->regenerate = true; // rebuild on load
        if (fe.mesh) {
            MeshSource src{fe.mesh->mesh_key, fe.mesh->material_key, fe.mesh->gltf,
                           fe.mesh->node};
            // Cache-only lookups: get() never creates a slot, so a missing key
            // cannot leave a permanently failed entry behind (audit C16).
            MeshRenderer mr;
            if (!src.mesh_key.empty()) {
                mr.mesh = assets.get<asset::MeshAsset>(assets.id_for(src.mesh_key));
            }
            if (!src.material_key.empty()) {
                mr.material =
                    assets.get<asset::MaterialAsset>(assets.id_for(src.material_key));
            }
            if (!mr.mesh.valid() || !mr.mesh.is_loaded()) {
                std::fprintf(stderr, "[scene] mesh key '%s' not resolvable; entity is mesh-less\n",
                             src.mesh_key.c_str());
            }
            r.emplace<MeshRenderer>(e, std::move(mr));
            // Re-adopt the skin/animator this primitive carries in its source
            // glTF (see the scratch harvest above): the instancing node's own.
            const SkinRef* skin = nullptr;
            if (src.gltf_node >= 0) {
                if (auto it = skin_by_node.find(skin_key(src.mesh_key, src.gltf_node));
                    it != skin_by_node.end()) {
                    skin = &it->second;
                }
            } else if (auto it = skin_by_mesh_key.find(src.mesh_key);
                       it != skin_by_mesh_key.end()) {
                skin = &it->second;
            }
            if (skin != nullptr) {
                r.emplace<SkinnedMesh>(e, skin->skin);
                // A file saved before #302 keeps its animator on the skinned
                // primitive: give it the model's, driving that skin alone.
                if (!fe.model && fe.object->contains("animator")) {
                    if (const auto it = model_animator.find(src.gltf_path);
                        it != model_animator.end()) {
                        r.emplace<Animator>(e, it->second);
                    }
                }
            }
            // Morph weights the file does not store (written before #302, or
            // by hand) start from the glTF's defaults.
            if (const auto it = morph_by_node.find(skin_key(src.mesh_key, src.gltf_node));
                it != morph_by_node.end() && !r.all_of<MorphWeights>(e)) {
                r.emplace<MorphWeights>(e, it->second);
            }
            r.emplace<MeshSource>(e, std::move(src));
        }
        if (fe.model) {
            // The node's rest pose and, on a model root, its Animator, from
            // the glTF as it is now.
            const auto it = node_by_key.find(node_key(fe.model->gltf, fe.model->node));
            ModelNode mn = it != node_by_key.end() ? it->second.node : ModelNode{};
            mn.gltf = fe.model->gltf;
            mn.node = fe.model->node;
            mn.model_root = fe.model->model_root;
            if (it == node_by_key.end()) {
                std::fprintf(stderr, "[scene] entities[%zu]: '%s' has no node %d; not animated\n", i,
                             fe.model->gltf.c_str(), fe.model->node);
            }
            r.emplace_or_replace<ModelNode>(e, std::move(mn));
            if (it != node_by_key.end() && it->second.animator && fe.object->contains("animator")) {
                r.emplace_or_replace<Animator>(e, *it->second.animator);
            }
        }
        if (const auto it = fe.object->find("animator");
            it != fe.object->end() && r.all_of<Animator>(e)) {
            if (auto ok = apply_component(r, e, "animator", *it, /*strict=*/false); !ok) {
                return fail("load_scene: '" + core::path_to_utf8(path) + "': entities[" +
                            std::to_string(i) + "]: " + ok.error().message);
            }
        }
    }

    // Hierarchy second pass (set_parent maintains the Children lists and
    // refuses cycles, which an edited file can contain).
    for (std::size_t i = 0; i < created.size(); ++i) {
        const int parent = (*file_entities)[i].parent;
        if (parent >= 0 &&
            !staging.set_parent(created[i], created[static_cast<std::size_t>(parent)])) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': entities[" + std::to_string(i) +
                        "].parent creates a cycle");
        }
    }

    // Joints third pass: the file stores the target as an entity index.
    for (std::size_t i = 0; i < created.size(); ++i) {
        const auto it = (*file_entities)[i].object->find("joint");
        if (it == (*file_entities)[i].object->end()) continue;
        json joint = *it;
        if (joint.is_object() && joint.contains("target") && !joint["target"].is_null()) {
            std::int64_t index = -1;
            if (!core::JsonFields::read_int(joint["target"], index) || index < 0 ||
                index >= static_cast<std::int64_t>(created.size()) ||
                index == static_cast<std::int64_t>(i)) {
                return fail("load_scene: '" + core::path_to_utf8(path) + "': entities[" + std::to_string(i) +
                            "].joint.target: expected the index of another entity, or null");
            }
            joint["target"] = entt::to_integral(created[static_cast<std::size_t>(index)]);
        }
        if (auto ok = apply_component(r, created[i], "joint", joint, /*strict=*/false); !ok) {
            return fail("load_scene: '" + core::path_to_utf8(path) + "': entities[" + std::to_string(i) +
                        "]: " + ok.error().message);
        }
    }

    for (std::string line : asset_report.warnings()) {
        line = "load_scene: '" + core::path_to_utf8(path) + "': " + line;
        std::fprintf(stderr, "[scene] %s\n", line.c_str());
        if (options.warnings != nullptr) options.warnings->push_back(std::move(line));
    }

    // #667: files the scene names that an asset manifest (assets.json) produces
    // and that are not on disk say so, with the manifest's fetch command,
    // instead of the scene silently drawing only what is procedural.
    {
        // A scene that names no `assets/...` path cannot use a manifest asset:
        // skip the directory scan (find_asset_manifests walks the project).
        const auto paths = scene_asset_paths(root);
        const auto manifests = paths.empty() ? std::vector<AssetManifest>{}
                                             : find_asset_manifests(options.project_root);
        auto refs = manifest_refs(manifests, paths);
        const auto missing = missing_refs(options.project_root, refs);
        for (const ManifestRef& m : missing) {
            std::fprintf(stderr, "[scene] load_scene: '%s': missing asset '%s' (%s): %s\n",
                         core::path_to_utf8(path).c_str(), m.asset_id.c_str(), m.manifest.c_str(),
                         m.path.c_str());
        }
        for (std::string& line : describe_missing(missing)) {
            line = "load_scene: '" + core::path_to_utf8(path) + "': " + line;
            std::fprintf(stderr, "[scene] %s\n", line.c_str());
            if (options.warnings != nullptr) options.warnings->push_back(std::move(line));
        }
        staging.set_manifest_refs(std::move(refs));
    }

    staging.tick(0.0F); // world transforms valid on return
    scene = std::move(staging);
    if (settings) *render_settings = *settings;
    if (environment != nullptr) *environment = std::move(file_environment);
    return {};
}

std::expected<void, core::Error>
run_scene_io_self_test(rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer) {
    asset::AssetManager assets;

    // A triangle mesh under a code-created cache key (the showcase pattern).
    auto mesh = assets.load<asset::MeshAsset>(
        "scene_io_test/tri", [&](const std::filesystem::path&) {
            MeshData d;
            d.vertices.resize(3);
            d.vertices[0].position = {0.0F, 0.0F, 0.0F};
            d.vertices[1].position = {1.0F, 0.0F, 0.0F};
            d.vertices[2].position = {0.0F, 1.0F, 0.0F};
            d.indices = {0, 1, 2};
            d.submeshes = {asset::SubMesh{0, 3, 0}};
            return upload_mesh(d, allocator, transfer);
        });
    if (!mesh.is_loaded()) return fail("scene io self-test: test mesh upload failed");

    Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity parent = scene.create_entity("parent");
    r.get<Transform>(parent).local = glm::mat4(2.0F);
    r.emplace<MeshRenderer>(parent, mesh, asset::AssetHandle<asset::MaterialAsset>{});
    r.emplace<MeshSource>(parent, "scene_io_test/tri", "", "");
    r.emplace<Collider>(parent, ColliderShape::capsule, glm::vec3(0.4F, 0.9F, 0.4F),
                        glm::vec3(0.0F, 0.1F, 0.0F), true);
    r.emplace<RigidBody>(parent, BodyMotion::kinematic, 4.0F);
    const entt::entity child = scene.create_entity("child");
    scene.set_parent(child, parent);
    r.emplace<PointLight>(child, glm::vec3(1.0F, 0.2F, 0.1F), 6.0F, 400.0F);

    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "quat3d_scene_io_test.json";
    if (auto s = save_scene(scene, file); !s) return std::unexpected(s.error());

    if (auto l = load_scene(scene, file, allocator, transfer, assets,
                            {.project_root = file.parent_path()});
        !l) {
        return std::unexpected(l.error());
    }
    std::error_code ec;
    std::filesystem::remove(file, ec);

    if (r.view<Transform>().size() != 2) {
        return fail("scene io self-test: entity count after load");
    }
    entt::entity loaded_parent = entt::null;
    entt::entity loaded_child = entt::null;
    for (const auto [e, name] : r.view<Name>().each()) {
        if (name.value == "parent") loaded_parent = e;
        if (name.value == "child") loaded_child = e;
    }
    if (loaded_parent == entt::null || loaded_child == entt::null) {
        return fail("scene io self-test: names lost");
    }
    if (const auto* p = r.try_get<Parent>(loaded_child);
        p == nullptr || p->entity != loaded_parent) {
        return fail("scene io self-test: hierarchy lost");
    }
    if (r.get<Transform>(loaded_parent).local[0][0] != 2.0F) {
        return fail("scene io self-test: transform lost");
    }
    const auto* col = r.try_get<Collider>(loaded_parent);
    if (col == nullptr || col->shape != ColliderShape::capsule || !col->is_sensor ||
        col->offset.y != 0.1F) {
        return fail("scene io self-test: collider lost");
    }
    const auto* rb = r.try_get<RigidBody>(loaded_parent);
    if (rb == nullptr || rb->motion != BodyMotion::kinematic || rb->mass != 4.0F) {
        return fail("scene io self-test: rigid body lost");
    }
    const auto* mr = r.try_get<MeshRenderer>(loaded_parent);
    if (mr == nullptr || !mr->mesh.is_loaded() || mr->mesh->vertex_count != 3) {
        return fail("scene io self-test: mesh reference not re-resolved");
    }
    const auto* pl = r.try_get<PointLight>(loaded_child);
    if (pl == nullptr || pl->radius != 6.0F) {
        return fail("scene io self-test: point light lost");
    }
    return {};
}

} // namespace engine::scene
