// glTF model -> ECS entities: skeletons, animation clips and the node
// hierarchy over already-uploaded mesh primitives. No GPU work, so the whole
// assembly (minus uploads) runs in CPU tests.

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <fastgltf/types.hpp>
#include <glm/glm.hpp>

#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "scene/gltf/internal.hpp"

namespace engine::scene::gltf_detail {

std::expected<std::vector<entt::entity>, core::Error>
build_model(const fastgltf::Asset& a, const std::string& key_prefix, asset::AssetManager& assets,
            Scene& scene, const MeshPrims& mesh_prims) {
    // Skeletons + animation clips, cached in the AssetManager. A skinned node
    // gets a SkinnedMesh (its skeleton) + an Animator playing the first clip.
    const std::vector<animation::SkeletonAsset> skeletons = extract_skeletons(a);
    std::vector<asset::AssetHandle<animation::SkeletonAsset>> skel_handles(skeletons.size());
    for (std::size_t i = 0; i < skeletons.size(); ++i) {
        skel_handles[i] = assets.load<animation::SkeletonAsset>(
            key_prefix + "#skin" + std::to_string(i),
            [&](const std::filesystem::path&) { return skeletons[i]; });
    }
    // Node globals in the glTF scene, for the skinned mesh nodes' frames.
    std::vector<int> parent_node(a.nodes.size(), -1);
    for (std::size_t ni = 0; ni < a.nodes.size(); ++ni) {
        for (std::size_t c : a.nodes[ni].children) {
            parent_node[c] = static_cast<int>(ni);
        }
    }
    std::vector<glm::mat4> node_global(a.nodes.size(), glm::mat4(1.0F));
    std::vector<char> node_done(a.nodes.size(), 0);
    std::function<glm::mat4(int)> node_global_of = [&](int ni) -> glm::mat4 {
        if (ni < 0) return glm::mat4(1.0F);
        if (node_done[ni] == 0) {
            node_global[ni] = node_global_of(parent_node[ni]) * node_local_matrix(a.nodes[ni]);
            node_done[ni] = 1;
        }
        return node_global[ni];
    };
    // Each skin's armature (its first root joint's parent frame): its scale
    // turns the compression error bounds from metres into skin units.
    std::vector<glm::mat4> skin_armature(skeletons.size(), glm::mat4(1.0F));
    for (std::size_t i = 0; i < skeletons.size(); ++i) {
        for (const animation::Joint& j : skeletons[i].joints) {
            if (j.parent < 0) {
                skin_armature[i] = j.parent_offset;
                break;
            }
        }
    }

    // Clips are ACL-compressed once, when they first enter the cache.
    std::vector<animation::AnimClipAsset> clips = extract_animations(a, key_prefix);
    const auto clip_key = [&](std::size_t i) { return key_prefix + "#anim" + std::to_string(i); };
    bool cached = !clips.empty();
    for (std::size_t i = 0; i < clips.size() && cached; ++i) {
        const auto h = assets.get<animation::AnimClipAsset>(asset::asset_id_from_path(clip_key(i)));
        cached = h.valid() && h.is_loaded();
    }
    if (!cached) compress_clips(clips, skeletons, skin_armature, key_prefix);
    std::vector<asset::AssetHandle<animation::AnimClipAsset>> clip_handles(clips.size());
    for (std::size_t i = 0; i < clips.size(); ++i) {
        clip_handles[i] = assets.load<animation::AnimClipAsset>(
            clip_key(i), [&](const std::filesystem::path&) { return clips[i]; });
    }

    // Walk the node hierarchy into ECS entities. Node TRS -> Transform.local; a
    // single-primitive mesh becomes a MeshRenderer on the node, a multi-primitive
    // mesh fans out into one child entity per primitive.
    std::vector<entt::entity> roots;
    entt::registry& reg = scene.registry();
    std::function<void(std::size_t, entt::entity)> build =
        [&](std::size_t node_index, entt::entity parent) {
            const fastgltf::Node& n = a.nodes[node_index];
            std::string name(n.name.begin(), n.name.end());
            const entt::entity e = scene.create_entity(std::move(name));
            reg.get<Transform>(e).local = node_local_matrix(n);
            // Animation channels reach the node through this (and scene
            // files re-bind it on load).
            const animation::JointPose rest = node_rest_pose(n);
            reg.emplace<ModelNode>(e, key_prefix, static_cast<int>(node_index),
                                   parent == entt::null, rest.translation, rest.rotation,
                                   rest.scale);
            if (parent != entt::null) {
                scene.set_parent(e, parent);
            } else {
                roots.push_back(e);
            }

            // Attach the skin to whichever entity carries the MeshRenderer;
            // the model root's Animator drives it.
            const auto attach_skin = [&](entt::entity ent) {
                if (n.skinIndex.has_value() && n.skinIndex.value() < skel_handles.size()) {
                    SkinnedMesh& sm = reg.emplace<SkinnedMesh>(
                        ent, skel_handles[n.skinIndex.value()], std::vector<glm::mat4>{});
                    // The glTF scene's frame seen from this entity: the joints
                    // carry their own ancestors (Joint::parent_offset), and the
                    // skinned mesh node's transform is ignored (glTF 2.0
                    // §3.7.3.3). The animation system multiplies the entity's
                    // Transform.world on top each tick, so moving the entity
                    // moves the model; for an untouched instance the product
                    // is the identity and the joints land where the file put
                    // them.
                    sm.root_transform =
                        glm::inverse(node_global_of(static_cast<int>(node_index)));
                }
            };

            // Morph weights (glTF 2.0 3.7.2.2): the node's, else its mesh's
            // defaults, else zero; clips with weights channels drive them.
            const auto attach_morph = [&](entt::entity ent) {
                const fastgltf::Mesh& mesh = a.meshes[n.meshIndex.value()];
                const std::size_t targets =
                    mesh.primitives.empty() ? 0 : mesh.primitives[0].targets.size();
                if (targets == 0) return;
                const auto& defaults = !n.weights.empty() ? n.weights : mesh.weights;
                MorphWeights& mw = reg.emplace<MorphWeights>(ent);
                mw.weights.assign(targets, 0.0F);
                for (std::size_t t = 0; t < targets && t < defaults.size(); ++t) {
                    mw.weights[t] = static_cast<float>(defaults[t]);
                }
                reg.get<ModelNode>(e).rest_weights = mw.weights;
            };

            if (n.meshIndex.has_value()) {
                const std::vector<PrimRef>& prims = mesh_prims[n.meshIndex.value()];
                if (prims.size() == 1) {
                    reg.emplace<MeshRenderer>(e, prims[0].mesh, prims[0].material);
                    reg.emplace<MeshSource>(e, prims[0].mesh_key, prims[0].material_key,
                                            key_prefix, static_cast<int>(node_index));
                    attach_skin(e);
                    attach_morph(e);
                } else {
                    for (std::size_t p = 0; p < prims.size(); ++p) {
                        const entt::entity pe = scene.create_entity(
                            std::string(n.name.begin(), n.name.end()) + ".prim" +
                            std::to_string(p));
                        scene.set_parent(pe, e);
                        reg.emplace<MeshRenderer>(pe, prims[p].mesh, prims[p].material);
                        reg.emplace<MeshSource>(pe, prims[p].mesh_key, prims[p].material_key,
                                                key_prefix, static_cast<int>(node_index));
                        attach_skin(pe);
                        attach_morph(pe);
                    }
                }
            }
            for (std::size_t child : n.children) {
                build(child, e);
            }
        };

    const std::size_t scene_index = a.defaultScene.value_or(0);
    if (scene_index < a.scenes.size()) {
        for (std::size_t root : a.scenes[scene_index].nodeIndices) {
            build(root, entt::null);
        }
    } else {
        // No scene block: roots are nodes not referenced as anyone's child.
        std::vector<bool> is_child(a.nodes.size(), false);
        for (const fastgltf::Node& n : a.nodes) {
            for (std::size_t c : n.children) is_child[c] = true;
        }
        for (std::size_t i = 0; i < a.nodes.size(); ++i) {
            if (!is_child[i]) build(i, entt::null);
        }
    }
    if (clip_handles.empty() || roots.empty()) return roots;

    // One Animator per model, on its root, drives every skin and animated
    // node below it from one clock. A file with several root nodes gets a
    // group entity to carry it (a model root with no node of its own).
    entt::entity model_root = roots.front();
    if (roots.size() > 1) {
        model_root = scene.create_entity(
            core::path_to_utf8(core::path_from_utf8(key_prefix).stem()));
        reg.emplace<ModelNode>(model_root, key_prefix, -1, true);
        for (const entt::entity r : roots) {
            reg.get<ModelNode>(r).model_root = false;
            (void)scene.set_parent(r, model_root);
        }
        roots = {model_root};
    }
    Animator& anim = reg.emplace<Animator>(model_root);
    anim.clip = clip_handles[0];
    anim.clips = clip_handles; // what the animator can switch to
    return roots;
}

} // namespace engine::scene::gltf_detail
