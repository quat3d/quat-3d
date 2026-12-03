// glTF scene graph -> ECS entities (meshes, materials, skins, animators).

#define GLM_ENABLE_EXPERIMENTAL

#include "engine/scene/gltf_loader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include <fastgltf/core.hpp>
#include <fastgltf/math.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include "engine/core/log.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "scene/gltf/internal.hpp"

namespace engine::scene {

namespace gltf_detail {

// ---------------------------------------------------------------------------
// Scene instantiation
// ---------------------------------------------------------------------------

std::expected<void, core::Error> validate_skin_bindings(const fastgltf::Asset& a) {
    // Per mesh: the largest weighted joint index over its triangle primitives
    // (computed on first use; most meshes are not skinned by any node).
    std::vector<std::optional<std::optional<std::uint32_t>>> mesh_max(a.meshes.size());
    for (std::size_t ni = 0; ni < a.nodes.size(); ++ni) {
        const fastgltf::Node& n = a.nodes[ni];
        if (!n.meshIndex.has_value() || !n.skinIndex.has_value()) continue;
        const std::size_t m = n.meshIndex.value();
        if (!mesh_max[m].has_value()) {
            std::optional<std::uint32_t> max_joint;
            for (const fastgltf::Primitive& prim : a.meshes[m].primitives) {
                if (prim.type != fastgltf::PrimitiveType::Triangles) continue;
                if (const auto pm = max_weighted_joint(a, prim)) {
                    max_joint = max_joint ? std::max(*max_joint, *pm) : *pm;
                }
            }
            mesh_max[m] = max_joint;
        }
        const std::size_t joint_count = a.skins[n.skinIndex.value()].joints.size();
        if (const std::optional<std::uint32_t> used = *mesh_max[m];
            used.has_value() && *used >= joint_count) {
            return fail("glTF: node " + std::to_string(ni) + " skins mesh " + std::to_string(m) +
                        " whose JOINTS_0 uses joint " + std::to_string(*used) + " but skin " +
                        std::to_string(n.skinIndex.value()) + " has " +
                        std::to_string(joint_count) + " joints");
        }
    }
    return {};
}

// Build ECS entities from a parsed glTF asset. File-local so both the path-based
// public entry and the in-memory self-test share it. `key_prefix` namespaces the
// AssetManager cache keys (so two files' meshes/materials don't collide).
std::expected<std::vector<entt::entity>, core::Error>
assemble_scene(const fastgltf::Asset& a, const std::string& key_prefix,
               rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer,
               asset::AssetManager& assets, Scene& scene, const GltfExtras* extras,
               const MeshLodTable& lods) {
    // Checked before anything is uploaded or cached.
    if (auto ok = validate_skin_bindings(a); !ok) return std::unexpected(ok.error());

    // Textures: decode + upload each image once, cached by "<path>#img<i>".
    // CPU decode / KTX2 transcode runs on worker threads inside
    // extract_textures; only the uploads below touch the device.
    auto tex_datas = extract_textures(a, transfer.texture_caps, {}, extras);
    if (!tex_datas) return std::unexpected(tex_datas.error());
    std::vector<asset::AssetHandle<asset::TextureAsset>> tex_handles(a.images.size());
    for (std::size_t i = 0; i < a.images.size(); ++i) {
        if ((*tex_datas)[i].pixels.empty()) continue; // KHR_texture_basisu fallback only
        const std::string k = key_prefix + "#img" + std::to_string(i);
        tex_handles[i] = assets.load<asset::TextureAsset>(
            k, [&](const std::filesystem::path&) {
                return upload_texture((*tex_datas)[i], allocator, transfer);
            });
    }

    // Materials: wire the decoded textures into each material's slots, upload.
    const std::vector<MaterialData> mat_datas = extract_materials(a, extras);
    const auto tex_or_null = [&](std::size_t image) {
        return image != no_texture ? tex_handles[image]
                                   : asset::AssetHandle<asset::TextureAsset>{};
    };
    std::vector<asset::AssetHandle<asset::MaterialAsset>> mat_handles(a.materials.size());
    for (std::size_t i = 0; i < a.materials.size(); ++i) {
        const MaterialData& md = mat_datas[i];
        asset::MaterialTextures textures;
        textures.base_color = tex_or_null(md.base_color_image);
        textures.normal = tex_or_null(md.normal_image);
        textures.metallic_roughness = tex_or_null(md.metallic_roughness_image);
        textures.emissive = tex_or_null(md.emissive_image);
        textures.occlusion = tex_or_null(md.occlusion_image);
        textures.thickness = tex_or_null(md.thickness_image);
        textures.height = tex_or_null(md.height_image);
        const std::string k = key_prefix + "#mat" + std::to_string(i);
        mat_handles[i] = assets.load<asset::MaterialAsset>(
            k, [&](const std::filesystem::path&) {
                return asset::upload_material(md.params, textures, allocator, transfer);
            });
    }

    // Mesh primitives: one MeshAsset (single submesh) + material handle each.
    // The cache keys ride along for MeshSource (scene serialization).
    MeshPrims mesh_prims(a.meshes.size());
    for (std::size_t m = 0; m < a.meshes.size(); ++m) {
        const fastgltf::Mesh& mesh = a.meshes[m];
        for (std::size_t p = 0; p < mesh.primitives.size(); ++p) {
            const fastgltf::Primitive& prim = mesh.primitives[p];
            if (prim.type != fastgltf::PrimitiveType::Triangles) continue;
            auto md = extract_primitive(a, prim, lods.of(m, p));
            if (!md) return std::unexpected(md.error());
            const MeshData prim_data = std::move(*md);
            const std::string k =
                key_prefix + "#mesh" + std::to_string(m) + ".prim" + std::to_string(p);
            PrimRef ref;
            ref.mesh = assets.load<asset::MeshAsset>(
                k, [&](const std::filesystem::path&) {
                    return upload_mesh(prim_data, allocator, transfer);
                });
            ref.mesh_key = k;
            if (prim.materialIndex.has_value()) {
                ref.material = mat_handles[prim.materialIndex.value()];
                ref.material_key =
                    key_prefix + "#mat" + std::to_string(prim.materialIndex.value());
            }
            mesh_prims[m].push_back(ref);
        }
    }

    return build_model(a, key_prefix, assets, scene, mesh_prims);
}

} // namespace gltf_detail

using namespace gltf_detail;

std::expected<std::vector<entt::entity>, core::Error>
GltfLoader::instantiate(const std::filesystem::path& path, rhi::GpuAllocator& allocator,
                        const rhi::TransferContext& transfer, asset::AssetManager& assets,
                        Scene& scene) {
    return instantiate(path, core::path_to_generic_utf8(path), {}, allocator, transfer, assets,
                       scene);
}

std::expected<std::vector<entt::entity>, core::Error>
GltfLoader::instantiate(const std::filesystem::path& file, const std::string& key,
                        const std::filesystem::path& uri_root, rhi::GpuAllocator& allocator,
                        const rhi::TransferContext& transfer, asset::AssetManager& assets,
                        Scene& scene) {
    // A file overwritten since it was last instantiated: its cached meshes,
    // textures and clips are forgotten so this load shows it as it is now.
    if (const std::size_t n = assets.refresh_source(key, file); n > 0) {
        core::log(core::LogLevel::info, "gltf", "{} changed on disk: reloaded ({} cached assets dropped)",
                  core::path_to_utf8(file), n);
    }
    auto data = read_gltf_file(file, uri_root);
    if (!data) return std::unexpected(data.error());
    GltfExtras extras;
    auto parsed = parse_gltf(*data, file.parent_path(), &extras, uri_root);
    if (!parsed) return std::unexpected(parsed.error());
    return assemble_scene(*parsed, key, allocator, transfer, assets, scene, &extras,
                          read_mesh_lods(file_bytes(*data), *parsed));
}

// ---------------------------------------------------------------------------
// Self-test
// ---------------------------------------------------------------------------

} // namespace engine::scene
