// FBX -> GLB (#338): load (fbx_scene.cpp), materials, meshes, the node
// hierarchy with local TRS, skins (inverse bind matrices = the clusters'
// geometry-to-bone matrices, which take a mesh vertex into the bone's space
// at bind time), animations; then export one GLB, parse it again with the
// runtime's validating parser, and only then move it into place.

#include <algorithm>
#include <cstring>
#include <system_error>

#include <fastgltf/core.hpp>
#include <nlohmann/json.hpp>
#include <ufbx.h>

#include "cook/fbx/internal.hpp"
#include "engine/core/utf8_path.hpp"
#include "scene/gltf/gltf_io.hpp"

namespace engine::cook {

namespace {

namespace fs = std::filesystem;
namespace gltf = scene::gltf_detail;
using namespace fbx_detail;

[[nodiscard]] std::string to_string(const ufbx_string& s) { return {s.data, s.length}; }

[[nodiscard]] fastgltf::TRS trs(const ufbx_transform& t) {
    fastgltf::TRS out;
    out.translation = {static_cast<float>(t.translation.x), static_cast<float>(t.translation.y),
                       static_cast<float>(t.translation.z)};
    out.rotation = fastgltf::math::fquat(static_cast<float>(t.rotation.x), static_cast<float>(t.rotation.y),
                                         static_cast<float>(t.rotation.z), static_cast<float>(t.rotation.w));
    out.scale = {static_cast<float>(t.scale.x), static_cast<float>(t.scale.y), static_cast<float>(t.scale.z)};
    return out;
}

// ufbx's affine 3x4 as a glTF column-major 4x4.
void push_matrix(const ufbx_matrix& m, std::vector<float>& out) {
    for (int c = 0; c < 4; ++c) {
        out.push_back(static_cast<float>(m.cols[c].x));
        out.push_back(static_cast<float>(m.cols[c].y));
        out.push_back(static_cast<float>(m.cols[c].z));
        out.push_back(c == 3 ? 1.0F : 0.0F);
    }
}

void use_extension(fastgltf::Asset& asset, std::string_view name) {
    if (std::none_of(asset.extensionsUsed.begin(), asset.extensionsUsed.end(),
                     [&](const auto& e) { return std::string_view(e) == name; })) {
        asset.extensionsUsed.emplace_back(name);
    }
}

[[nodiscard]] std::uint32_t max_influences(const ufbx_skin_deformer& skin) {
    std::uint32_t most = 0;
    for (const ufbx_skin_vertex& v : skin.vertices) most = std::max(most, v.num_weights);
    return most;
}

// Writes `asset` to `output` through a temporary file that must parse and
// validate first; its external files must lie in `uri_root`.
[[nodiscard]] std::expected<void, core::Error> export_validated(fastgltf::Asset& asset, const fs::path& out,
                                                                const fs::path& uri_root) {
    const fs::path output = fs::absolute(out);
    fs::path partial = output;
    partial += ".partial";
    fastgltf::FileExporter exporter;
    if (const fastgltf::Error e = exporter.writeGltfBinary(asset, partial); e != fastgltf::Error::None) {
        return fail("writing '" + core::path_to_utf8(output) + "' failed: " +
                    std::string(fastgltf::getErrorMessage(e)));
    }
    const auto remove_partial = [&] {
        std::error_code ec;
        fs::remove(partial, ec);
    };
    auto data = fastgltf::GltfDataBuffer::FromPath(partial);
    if (data.error() != fastgltf::Error::None) {
        remove_partial();
        return fail("cannot read back '" + core::path_to_utf8(partial) + "'");
    }
    // External textures were confined to the texture root when converting;
    // the read-back holds the URIs to the same root.
    if (auto parsed = gltf::parse_gltf(data.get(), output.parent_path(), nullptr, uri_root);
        !parsed) {
        remove_partial();
        return fail("the converted glTF does not pass validation: " + parsed.error().message);
    }
    std::error_code ec;
    fs::rename(partial, output, ec);
    if (ec) {
        remove_partial();
        return fail("cannot move the result to '" + core::path_to_utf8(output) + "': " + ec.message());
    }
    return {};
}

} // namespace

namespace fbx_detail {

std::size_t GlbBuilder::add_view(std::span<const std::byte> bytes, std::optional<std::size_t> stride,
                                 std::optional<fastgltf::BufferTarget> target) {
    data_.resize((data_.size() + 3) / 4 * 4);
    fastgltf::BufferView v{};
    v.bufferIndex = 0;
    v.byteOffset = data_.size();
    v.byteLength = bytes.size();
    if (stride) v.byteStride = *stride;
    if (target) v.target = *target;
    data_.insert(data_.end(), bytes.begin(), bytes.end());
    asset_.bufferViews.push_back(std::move(v));
    return asset_.bufferViews.size() - 1;
}

namespace {

[[nodiscard]] std::size_t components(fastgltf::AccessorType t) {
    return fastgltf::getNumComponents(t);
}

template <typename T>
std::size_t add_accessor(fastgltf::Asset& asset, GlbBuilder& glb, std::span<const T> values,
                         fastgltf::AccessorType type, fastgltf::ComponentType component, bool bounds,
                         std::optional<fastgltf::BufferTarget> target) {
    const std::size_t n = components(type);
    const std::size_t view = glb.add_view(std::as_bytes(values), std::nullopt, target);
    fastgltf::Accessor a{};
    a.bufferViewIndex = view;
    a.byteOffset = 0;
    a.count = values.size() / n;
    a.type = type;
    a.componentType = component;
    if (bounds && a.count > 0) {
        auto lo = fastgltf::AccessorBoundsArray::ForType<double>(n);
        auto hi = fastgltf::AccessorBoundsArray::ForType<double>(n);
        for (std::size_t c = 0; c < n; ++c) {
            double mn = static_cast<double>(values[c]);
            double mx = mn;
            for (std::size_t i = 1; i < a.count; ++i) {
                const auto v = static_cast<double>(values[i * n + c]);
                mn = std::min(mn, v);
                mx = std::max(mx, v);
            }
            lo.set<double>(c, mn);
            hi.set<double>(c, mx);
        }
        a.min = std::move(lo);
        a.max = std::move(hi);
    }
    asset.accessors.push_back(std::move(a));
    return asset.accessors.size() - 1;
}

} // namespace

std::size_t GlbBuilder::add_floats(std::span<const float> values, fastgltf::AccessorType type, bool bounds,
                                   std::optional<fastgltf::BufferTarget> target) {
    return add_accessor(asset_, *this, values, type, fastgltf::ComponentType::Float, bounds, target);
}

std::size_t GlbBuilder::add_u16(std::span<const std::uint16_t> values, fastgltf::AccessorType type,
                                std::optional<fastgltf::BufferTarget> target) {
    return add_accessor(asset_, *this, values, type, fastgltf::ComponentType::UnsignedShort, false, target);
}

std::size_t GlbBuilder::add_u8(std::span<const std::uint8_t> values, fastgltf::AccessorType type,
                               std::optional<fastgltf::BufferTarget> target) {
    return add_accessor(asset_, *this, values, type, fastgltf::ComponentType::UnsignedByte, false, target);
}

std::size_t GlbBuilder::add_indices(std::span<const std::uint32_t> indices) {
    return add_accessor(asset_, *this, indices, fastgltf::AccessorType::Scalar,
                        fastgltf::ComponentType::UnsignedInt, false, fastgltf::BufferTarget::ElementArrayBuffer);
}

std::size_t GlbBuilder::add_image(std::span<const std::byte> encoded, fastgltf::MimeType mime, std::string name) {
    const std::size_t view = add_view(encoded, std::nullopt, std::nullopt);
    fastgltf::Image img;
    img.data = fastgltf::sources::BufferView{view, mime};
    img.name = std::move(name);
    asset_.images.push_back(std::move(img));
    return asset_.images.size() - 1;
}

void GlbBuilder::finish() {
    asset_.buffers.clear();
    if (data_.empty()) return; // glTF buffers must not be empty
    data_.resize((data_.size() + 3) / 4 * 4);
    fastgltf::Buffer b{};
    b.byteLength = data_.size();
    b.data = fastgltf::sources::Vector{std::move(data_), fastgltf::MimeType::None};
    asset_.buffers.push_back(std::move(b));
}

} // namespace fbx_detail

std::expected<FbxReport, core::Error> inspect_fbx(const fs::path& input, const FbxConvertOptions& options) {
    auto scene = load_scene(input, options.limits);
    if (!scene) return std::unexpected(scene.error());
    const ufbx_scene& s = **scene;
    FbxReport r;
    describe_scene(s, r);
    for (const ufbx_mesh* m : s.meshes) {
        FbxMeshInfo info;
        info.name = to_string(m->name);
        info.vertices = static_cast<std::uint32_t>(m->num_vertices);
        info.triangles = static_cast<std::uint32_t>(m->num_triangles);
        info.uv_sets = static_cast<std::uint32_t>(m->uv_sets.count);
        info.materials = static_cast<std::uint32_t>(m->materials.count);
        info.tangents = m->vertex_tangent.exists;
        info.skinned = m->skin_deformers.count > 0;
        if (info.skinned) {
            const ufbx_skin_deformer& skin = *m->skin_deformers.data[0];
            FbxSkinInfo si;
            si.mesh = info.name;
            si.joints = static_cast<std::uint32_t>(skin.clusters.count);
            si.max_influences = max_influences(skin);
            for (const ufbx_skin_vertex& v : skin.vertices) si.reduced_vertices += v.num_weights > 4 ? 1 : 0;
            r.skins.push_back(si);
        }
        r.meshes.push_back(std::move(info));
    }
    for (const ufbx_material* m : s.materials) {
        FbxMaterialInfo info;
        info.name = to_string(m->name);
        info.model = material_model_name(m->shader_type);
        info.approximated = m->shader_type == UFBX_SHADER_FBX_LAMBERT || m->shader_type == UFBX_SHADER_FBX_PHONG ||
                            m->shader_type == UFBX_SHADER_UNKNOWN ||
                            m->shader_type == UFBX_SHADER_3DS_MAX_PBR_SPEC_GLOSS;
        r.materials.push_back(std::move(info));
    }
    for (const ufbx_texture* t : s.textures) {
        if (t->type != UFBX_TEXTURE_FILE) continue;
        if (t->content.size > 0) {
            ++r.textures_embedded;
        } else {
            ++r.textures_external;
        }
    }
    describe_animations(s, options, r);
    return r;
}

std::expected<FbxReport, core::Error> convert_fbx(const fs::path& input, const fs::path& output,
                                                  const FbxConvertOptions& options) {
    if (output.extension() != ".glb") return fail("the output must be a .glb file");
    auto loaded = load_scene(input, options.limits);
    if (!loaded) return std::unexpected(loaded.error());
    const ufbx_scene& scene = **loaded;
    FbxReport report;
    describe_scene(scene, report);

    fastgltf::Asset asset;
    asset.assetInfo = fastgltf::AssetInfo{};
    asset.assetInfo->gltfVersion = "2.0";
    asset.assetInfo->generator = "quat-cook FBX import (ufbx)";
    GlbBuilder glb(asset);

    // Materials (textures are resolved relative to the FBX file, confined to
    // the texture root).
    const fs::path fbx_dir = fs::absolute(input).parent_path();
    TextureResolver textures(fbx_dir, options.texture_root.value_or(fbx_dir),
                             fs::absolute(output).parent_path(), options.limits);
    MaterialContext mctx{asset, glb, textures, report, options.limits.max_texture_side,
                         options.limits.max_texture_pixels, {}, {}, {}};
    std::unordered_map<std::uint32_t, std::size_t> materials;
    for (const ufbx_material* m : scene.materials) materials[m->typed_id] = convert_material(*m, mctx);

    // Meshes.
    GeometryContext gctx{asset, glb, report, materials};
    std::unordered_map<std::uint32_t, ConvertedMesh> meshes;
    for (const ufbx_mesh* m : scene.meshes) {
        if (m->instances.count == 0) continue; // not placed in the scene
        auto converted = convert_mesh(*m, gctx);
        if (!converted) return std::unexpected(converted.error());
        meshes[m->typed_id] = *converted;
    }

    // Nodes (the implicit root is dropped; its children are the scene).
    std::vector<std::optional<std::size_t>> node_index(scene.nodes.count);
    for (const ufbx_node* n : scene.nodes) {
        if (n->is_root) continue;
        node_index[n->typed_id] = asset.nodes.size();
        fastgltf::Node node;
        node.name = to_string(n->name);
        node.transform = trs(n->local_transform);
        asset.nodes.push_back(std::move(node));
    }
    fastgltf::Scene gscene;
    gscene.name = "Scene";
    std::unordered_map<std::uint32_t, std::size_t> skins; // skin deformer typed id -> glTF skin
    for (const ufbx_node* n : scene.nodes) {
        if (n->is_root) {
            for (const ufbx_node* c : n->children) gscene.nodeIndices.push_back(*node_index[c->typed_id]);
            continue;
        }
        fastgltf::Node& node = asset.nodes[*node_index[n->typed_id]];
        for (const ufbx_node* c : n->children) node.children.push_back(*node_index[c->typed_id]);
        if (n->mesh == nullptr) continue;
        const auto m = meshes.find(n->mesh->typed_id);
        if (m == meshes.end()) continue;
        node.meshIndex = m->second.mesh;
        if (!m->second.skin_deformer) continue;
        const std::uint32_t sid = *m->second.skin_deformer;
        if (auto hit = skins.find(sid); hit != skins.end()) {
            node.skinIndex = hit->second;
            continue;
        }
        const ufbx_skin_deformer& deformer = *scene.skin_deformers.data[sid];
        fastgltf::Skin skin;
        skin.name = to_string(deformer.name);
        std::vector<float> ibm;
        for (const ufbx_skin_cluster* cl : deformer.clusters) {
            if (cl->bone_node == nullptr || !node_index[cl->bone_node->typed_id]) {
                return fail("skin '" + std::string(skin.name) + "' has a bone that is not a scene node");
            }
            skin.joints.push_back(*node_index[cl->bone_node->typed_id]);
            push_matrix(cl->geometry_to_bone, ibm);
        }
        skin.inverseBindMatrices = glb.add_floats(ibm, fastgltf::AccessorType::Mat4, false, std::nullopt);
        asset.skins.push_back(std::move(skin));
        skins[sid] = asset.skins.size() - 1;
        node.skinIndex = skins[sid];
    }
    asset.scenes.push_back(std::move(gscene));
    asset.defaultScene = 0;

    if (auto ok = convert_animations(scene, node_index, options, asset, glb, report); !ok) {
        return std::unexpected(ok.error());
    }
    report.textures_embedded = textures.embedded;
    report.textures_external = textures.external;
    report.textures_missing = textures.missing;

    for (const fastgltf::Material& m : asset.materials) {
        if (m.emissiveStrength != 1.0F) use_extension(asset, "KHR_materials_emissive_strength");
        if (m.transmission) use_extension(asset, "KHR_materials_transmission");
    }
    if (asset.meshes.empty() && asset.animations.empty()) {
        return fail("'" + core::path_to_utf8(input) +
                    "' has no meshes placed in its scene and no animations: nothing to convert");
    }
    if (asset.meshes.empty()) report.notes.push_back("the file has no meshes: animation only");
    glb.finish();
    if (auto ok = export_validated(asset, output, fs::absolute(options.texture_root.value_or(fbx_dir)));
        !ok) {
        return std::unexpected(ok.error());
    }
    return report;
}

std::string fbx_report_json(const FbxReport& r) {
    using nlohmann::json;
    json j;
    j["fbx_version"] = r.file_version;
    j["ascii"] = r.ascii;
    j["creator"] = r.creator;
    j["source_up_axis"] = r.source_up_axis;
    j["source_front_axis"] = r.source_front_axis;
    j["source_unit_meters"] = r.source_unit_meters;
    j["axes_converted"] = r.axes_converted;
    j["units_converted"] = r.units_converted;
    j["nodes"] = r.nodes;
    j["meshes"] = json::array();
    for (const FbxMeshInfo& m : r.meshes) {
        j["meshes"].push_back({{"name", m.name}, {"vertices", m.vertices}, {"triangles", m.triangles},
                               {"uv_sets", m.uv_sets}, {"materials", m.materials}, {"skinned", m.skinned},
                               {"tangents", m.tangents}});
    }
    j["skins"] = json::array();
    for (const FbxSkinInfo& s : r.skins) {
        j["skins"].push_back({{"mesh", s.mesh}, {"joints", s.joints}, {"max_influences", s.max_influences},
                              {"reduced_vertices", s.reduced_vertices}});
    }
    j["clips"] = json::array();
    for (const FbxClipInfo& c : r.clips) {
        j["clips"].push_back({{"name", c.name}, {"seconds", c.seconds}, {"nodes", c.nodes}});
    }
    j["materials"] = json::array();
    for (const FbxMaterialInfo& m : r.materials) {
        j["materials"].push_back({{"name", m.name}, {"model", m.model}, {"approximated", m.approximated}});
    }
    j["textures"] = {{"embedded", r.textures_embedded}, {"external", r.textures_external},
                     {"missing", r.textures_missing}};
    j["notes"] = r.notes;
    return j.dump(2, ' ', false, json::error_handler_t::replace);
}

} // namespace engine::cook
