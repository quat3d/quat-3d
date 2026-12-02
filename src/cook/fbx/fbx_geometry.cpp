// FBX meshes -> glTF triangle primitives (#338): one primitive per material
// part, faces triangulated by ufbx (ear clipping that handles concave
// polygons), identical corners welded with ufbx_generate_indices, every UV
// set as TEXCOORD_n with V flipped to glTF's top-left origin, normals,
// tangents with their handedness in w, and skin influences cut to the four
// strongest and renormalised (glTF's JOINTS_0 / WEIGHTS_0).

#include <algorithm>
#include <array>
#include <cmath>

#include <ufbx.h>

#include "cook/fbx/internal.hpp"
#include "scene/gltf/gltf_io.hpp"

namespace engine::cook::fbx_detail {

namespace {

namespace gltf = scene::gltf_detail;

// Most UV sets carried over (glTF allows any number; viewers rarely read
// more than a few, and the engine reads TEXCOORD_0).
constexpr std::size_t k_max_uv_sets = 8;
constexpr std::size_t k_influences = 4;

[[nodiscard]] std::string to_string(const ufbx_string& s) { return {s.data, s.length}; }

// The per-corner layout, in floats.
struct Layout {
    std::size_t uv_sets = 0;
    bool        tangents = false;
    bool        skinned = false;
    [[nodiscard]] std::size_t normal() const { return 3; }
    [[nodiscard]] std::size_t tangent() const { return 6; }
    [[nodiscard]] std::size_t uv(std::size_t k) const { return 6 + (tangents ? 4 : 0) + 2 * k; }
    [[nodiscard]] std::size_t joints() const { return uv(uv_sets); }
    [[nodiscard]] std::size_t weights() const { return joints() + k_influences; }
    [[nodiscard]] std::size_t floats() const { return skinned ? weights() + k_influences : joints(); }
};

// Counted per logical vertex (a vertex appears in several corners).
struct SkinStats {
    std::uint32_t             max_influences = 0;
    std::uint32_t             reduced = 0;
    std::uint32_t             unweighted = 0;
    std::vector<std::uint8_t> seen;

    // True the first time `vi` is seen.
    bool first(std::uint32_t vi) {
        if (vi >= seen.size()) seen.resize(std::size_t{vi} + 1, 0);
        const bool was = seen[vi] != 0;
        seen[vi] = 1;
        return !was;
    }
};

// The four strongest influences of logical vertex `vi`, renormalised.
void skin_corner(const ufbx_skin_deformer& skin, std::uint32_t vi, float* joints, float* weights,
                 SkinStats& stats) {
    std::fill(joints, joints + k_influences, 0.0F);
    std::fill(weights, weights + k_influences, 0.0F);
    const bool first = stats.first(vi);
    if (vi >= skin.vertices.count) {
        weights[0] = 1.0F;
        if (first) ++stats.unweighted;
        return;
    }
    const ufbx_skin_vertex& sv = skin.vertices.data[vi];
    stats.max_influences = std::max(stats.max_influences, sv.num_weights);
    if (first && sv.num_weights > k_influences) ++stats.reduced;
    // ufbx sorts a vertex's weights by decreasing weight.
    const std::size_t n = std::min<std::size_t>(sv.num_weights, k_influences);
    double sum = 0.0;
    for (std::size_t k = 0; k < n; ++k) {
        const ufbx_skin_weight& w = skin.weights.data[sv.weight_begin + k];
        joints[k] = static_cast<float>(w.cluster_index);
        weights[k] = static_cast<float>(w.weight);
        sum += w.weight;
    }
    if (n == 0 || sum <= 0.0) {
        std::fill(weights, weights + k_influences, 0.0F);
        weights[0] = 1.0F;
        if (first) ++stats.unweighted;
        return;
    }
    for (std::size_t k = 0; k < n; ++k) weights[k] = static_cast<float>(weights[k] / sum);
}

void write_corner(const ufbx_mesh& mesh, const ufbx_skin_deformer* skin, const Layout& l,
                  std::uint32_t ix, float* out, SkinStats& stats) {
    const ufbx_vec3 p = ufbx_get_vertex_vec3(&mesh.vertex_position, ix);
    out[0] = static_cast<float>(p.x);
    out[1] = static_cast<float>(p.y);
    out[2] = static_cast<float>(p.z);
    ufbx_vec3 n{};
    if (mesh.vertex_normal.exists) n = ufbx_get_vertex_vec3(&mesh.vertex_normal, ix);
    out[l.normal() + 0] = static_cast<float>(n.x);
    out[l.normal() + 1] = static_cast<float>(n.y);
    out[l.normal() + 2] = static_cast<float>(n.z);
    if (l.tangents) {
        const ufbx_vec3 t = ufbx_get_vertex_vec3(&mesh.vertex_tangent, ix);
        const ufbx_vec3 b = ufbx_get_vertex_vec3(&mesh.vertex_bitangent, ix);
        // Handedness: the FBX bitangent points along +V, which is the glTF
        // bitangent cross(N, T) * w (the normal map's +Y).
        const double cx = n.y * t.z - n.z * t.y;
        const double cy = n.z * t.x - n.x * t.z;
        const double cz = n.x * t.y - n.y * t.x;
        const double w = (cx * b.x + cy * b.y + cz * b.z) < 0.0 ? -1.0 : 1.0;
        float* o = out + l.tangent();
        o[0] = static_cast<float>(t.x);
        o[1] = static_cast<float>(t.y);
        o[2] = static_cast<float>(t.z);
        o[3] = static_cast<float>(w);
    }
    for (std::size_t k = 0; k < l.uv_sets; ++k) {
        const ufbx_vertex_vec2& set = mesh.uv_sets.data[k].vertex_uv;
        const ufbx_vec2 uv = set.exists ? ufbx_get_vertex_vec2(&set, ix) : ufbx_vec2{};
        out[l.uv(k) + 0] = static_cast<float>(uv.x);
        out[l.uv(k) + 1] = static_cast<float>(1.0 - uv.y); // FBX: bottom-left origin
    }
    if (l.skinned) {
        skin_corner(*skin, mesh.vertex_indices.data[ix], out + l.joints(), out + l.weights(), stats);
    }
}

// Column `offset` (`width` floats) of every vertex, as a flat array.
[[nodiscard]] std::vector<float> column(const std::vector<float>& v, std::size_t stride,
                                        std::size_t count, std::size_t offset, std::size_t width) {
    std::vector<float> out(count * width);
    for (std::size_t i = 0; i < count; ++i) {
        std::copy_n(v.data() + i * stride + offset, width, out.data() + i * width);
    }
    return out;
}

} // namespace

std::expected<ConvertedMesh, core::Error> convert_mesh(const ufbx_mesh& mesh, GeometryContext& ctx) {
    const std::string name = to_string(mesh.name);
    const std::uint64_t corners = std::uint64_t{mesh.num_triangles} * 3;
    if (ctx.indices + corners > gltf::k_max_indices) {
        return fail("mesh '" + name + "': the file has more than " +
                    std::to_string(gltf::k_max_indices / 3) + " triangles (the loader's limit)");
    }
    if (!mesh.vertex_position.exists) return fail("mesh '" + name + "' has no vertex positions");

    const ufbx_skin_deformer* skin = mesh.skin_deformers.count > 0 ? mesh.skin_deformers.data[0] : nullptr;
    if (skin != nullptr && skin->clusters.count == 0) skin = nullptr;
    if (mesh.skin_deformers.count > 1) {
        ctx.report.notes.push_back("mesh '" + name + "': only the first of " +
                                   std::to_string(mesh.skin_deformers.count) + " skin deformers is used");
    }
    if (skin != nullptr && skin->clusters.count > 65535) {
        return fail("mesh '" + name + "': the skin has more than 65535 bones");
    }
    Layout l;
    l.uv_sets = std::min<std::size_t>(mesh.uv_sets.count, k_max_uv_sets);
    if (mesh.uv_sets.count > k_max_uv_sets) {
        ctx.report.notes.push_back("mesh '" + name + "': UV sets beyond the first " +
                                   std::to_string(k_max_uv_sets) + " are dropped");
    }
    l.tangents = mesh.vertex_tangent.exists && mesh.vertex_bitangent.exists && mesh.vertex_normal.exists;
    l.skinned = skin != nullptr;
    const std::size_t stride = l.floats();

    fastgltf::Mesh out;
    out.name = name;
    FbxMeshInfo info;
    info.name = name;
    info.uv_sets = static_cast<std::uint32_t>(l.uv_sets);
    info.skinned = l.skinned;
    info.tangents = l.tangents;
    SkinStats stats;
    std::vector<std::uint32_t> tri(std::max<std::size_t>(mesh.max_face_triangles, 1) * 3);

    for (const ufbx_mesh_part& part : mesh.material_parts) {
        if (part.num_triangles == 0) continue;
        std::vector<float> verts(part.num_triangles * 3 * stride);
        std::size_t n = 0;
        for (const std::uint32_t fi : part.face_indices) {
            const ufbx_face face = mesh.faces.data[fi];
            const std::uint32_t count = ufbx_triangulate_face(tri.data(), tri.size(), &mesh, face);
            for (std::uint32_t c = 0; c < count * 3 && n < part.num_triangles * 3; ++c, ++n) {
                write_corner(mesh, skin, l, tri[c], verts.data() + n * stride, stats);
            }
        }
        std::vector<std::uint32_t> indices(n);
        ufbx_vertex_stream stream{verts.data(), n, stride * sizeof(float)};
        ufbx_error error{};
        const std::size_t count = ufbx_generate_indices(&stream, 1, indices.data(), n, nullptr, &error);
        if (error.type != UFBX_ERROR_NONE) return fail("mesh '" + name + "': welding vertices failed");
        ctx.vertices += count;
        ctx.indices += n;
        if (ctx.vertices > gltf::k_max_vertices) {
            return fail("the file has more than " + std::to_string(gltf::k_max_vertices) +
                        " vertices (the loader's limit)");
        }
        info.vertices += static_cast<std::uint32_t>(count);
        info.triangles += static_cast<std::uint32_t>(n / 3);

        fastgltf::Primitive prim;
        const auto attr = [&](const char* attr_name, std::size_t accessor) {
            prim.attributes.emplace_back(fastgltf::Attribute{attr_name, accessor});
        };
        attr("POSITION", ctx.glb.add_floats(column(verts, stride, count, 0, 3), fastgltf::AccessorType::Vec3, true));
        attr("NORMAL", ctx.glb.add_floats(column(verts, stride, count, l.normal(), 3), fastgltf::AccessorType::Vec3));
        if (l.tangents) {
            attr("TANGENT", ctx.glb.add_floats(column(verts, stride, count, l.tangent(), 4),
                                               fastgltf::AccessorType::Vec4));
        }
        for (std::size_t k = 0; k < l.uv_sets; ++k) {
            const std::string uv_name = "TEXCOORD_" + std::to_string(k);
            const std::size_t uv = ctx.glb.add_floats(column(verts, stride, count, l.uv(k), 2), fastgltf::AccessorType::Vec2);
            prim.attributes.emplace_back(fastgltf::Attribute{uv_name.c_str(), uv});
        }
        if (l.skinned) {
            const std::vector<float> j = column(verts, stride, count, l.joints(), k_influences);
            if (skin->clusters.count <= 256) {
                std::vector<std::uint8_t> j8(j.size());
                std::transform(j.begin(), j.end(), j8.begin(), [](float v) { return static_cast<std::uint8_t>(v); });
                attr("JOINTS_0", ctx.glb.add_u8(j8, fastgltf::AccessorType::Vec4, fastgltf::BufferTarget::ArrayBuffer));
            } else {
                std::vector<std::uint16_t> j16(j.size());
                std::transform(j.begin(), j.end(), j16.begin(), [](float v) { return static_cast<std::uint16_t>(v); });
                attr("JOINTS_0", ctx.glb.add_u16(j16, fastgltf::AccessorType::Vec4, fastgltf::BufferTarget::ArrayBuffer));
            }
            attr("WEIGHTS_0", ctx.glb.add_floats(column(verts, stride, count, l.weights(), k_influences),
                                                 fastgltf::AccessorType::Vec4));
        }
        prim.indicesAccessor = ctx.glb.add_indices(indices);
        prim.type = fastgltf::PrimitiveType::Triangles;
        if (part.index < mesh.materials.count) {
            const auto m = ctx.materials.find(mesh.materials.data[part.index]->typed_id);
            if (m != ctx.materials.end()) prim.materialIndex = m->second;
        }
        out.primitives.push_back(std::move(prim));
        ++info.materials;
    }
    if (out.primitives.empty()) return fail("mesh '" + name + "' has no triangles");

    if (l.skinned) {
        FbxSkinInfo s;
        s.mesh = name;
        s.joints = static_cast<std::uint32_t>(skin->clusters.count);
        s.max_influences = stats.max_influences;
        s.reduced_vertices = stats.reduced;
        ctx.report.skins.push_back(s);
        if (stats.reduced > 0) {
            ctx.report.notes.push_back("mesh '" + name + "': " + std::to_string(stats.reduced) +
                                       " vertices had more than 4 bone influences (up to " +
                                       std::to_string(stats.max_influences) +
                                       "); kept the 4 strongest, renormalised");
        }
        if (stats.unweighted > 0) {
            ctx.report.notes.push_back("mesh '" + name + "': " + std::to_string(stats.unweighted) +
                                       " vertices had no bone weight; bound to the skin's first bone");
        }
    }
    ctx.report.meshes.push_back(std::move(info));
    ctx.asset.meshes.push_back(std::move(out));
    ConvertedMesh result;
    result.mesh = ctx.asset.meshes.size() - 1;
    if (l.skinned) result.skin_deformer = skin->typed_id;
    return result;
}

} // namespace engine::cook::fbx_detail
