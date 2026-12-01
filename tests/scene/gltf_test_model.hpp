#pragma once

// Synthetic glTF models for the animation tests (#300, #301, #302): a small
// builder for the JSON + embedded buffer, the model's assembly into a scene
// without a GPU (gltf_detail::build_model over unloaded primitives), and a
// CPU reference for skinning computed straight from the glTF 2.0 spec
// (§3.7.3: joint matrix = global(joint) * inverse_bind, the skinned mesh
// node's own transform ignored).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <fastgltf/core.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/scene/animation_system.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "scene/gltf/internal.hpp"
#include "support/expect_ok.hpp"

namespace quat::test::gltf_model {

namespace g = engine::scene::gltf_detail;
using nlohmann::json;

// Builds a glTF document whose binary data lives in one base64 buffer.
class Builder {
public:
    json doc = {{"asset", {{"version", "2.0"}}}};

    // Appends `bytes` as a buffer view + accessor; returns the accessor index.
    int accessor(const void* data, std::size_t bytes, int component_type, std::size_t count,
                 const char* type, const json& extra = json::object()) {
        while (bin_.size() % 4 != 0) bin_.push_back(std::byte{0});
        const std::size_t offset = bin_.size();
        bin_.resize(offset + bytes);
        std::memcpy(bin_.data() + offset, data, bytes);
        doc["bufferViews"].push_back(
            {{"buffer", 0}, {"byteOffset", offset}, {"byteLength", bytes}});
        json acc = {{"bufferView", doc["bufferViews"].size() - 1},
                    {"componentType", component_type},
                    {"count", count},
                    {"type", type}};
        acc.update(extra);
        doc["accessors"].push_back(acc);
        return static_cast<int>(doc["accessors"].size() - 1);
    }
    int floats(const std::vector<float>& v, const char* type, std::size_t per,
               const json& extra = json::object()) {
        return accessor(v.data(), v.size() * sizeof(float), 5126, v.size() / per, type, extra);
    }
    int positions(const std::vector<glm::vec3>& p) {
        glm::vec3 lo(1e30F), hi(-1e30F);
        std::vector<float> f;
        for (const glm::vec3& v : p) {
            lo = glm::min(lo, v);
            hi = glm::max(hi, v);
            f.insert(f.end(), {v.x, v.y, v.z});
        }
        return floats(f, "VEC3", 3,
                      {{"min", {lo.x, lo.y, lo.z}}, {"max", {hi.x, hi.y, hi.z}}});
    }
    // JOINTS_0 as UNSIGNED_BYTE (5121) or UNSIGNED_SHORT (5123).
    int joints(const std::vector<glm::uvec4>& j, int component_type) {
        if (component_type == 5121) {
            std::vector<std::uint8_t> b;
            for (const glm::uvec4& v : j) {
                for (int c = 0; c < 4; ++c) b.push_back(static_cast<std::uint8_t>(v[c]));
            }
            return accessor(b.data(), b.size(), 5121, j.size(), "VEC4");
        }
        std::vector<std::uint16_t> s;
        for (const glm::uvec4& v : j) {
            for (int c = 0; c < 4; ++c) s.push_back(static_cast<std::uint16_t>(v[c]));
        }
        return accessor(s.data(), s.size() * 2, 5123, j.size(), "VEC4");
    }
    int vec4s(const std::vector<glm::vec4>& w) {
        std::vector<float> f;
        for (const glm::vec4& v : w) f.insert(f.end(), {v.x, v.y, v.z, v.w});
        return floats(f, "VEC4", 4);
    }
    int mat4s(const std::vector<glm::mat4>& m) {
        std::vector<float> f;
        for (const glm::mat4& x : m) {
            for (int c = 0; c < 4; ++c) {
                for (int r = 0; r < 4; ++r) f.push_back(x[c][r]);
            }
        }
        return floats(f, "MAT4", 16);
    }
    int scalars(const std::vector<float>& v) { return floats(v, "SCALAR", 1,
        {{"min", {v.empty() ? 0.0F : v.front()}}, {"max", {v.empty() ? 0.0F : v.back()}}}); }

    [[nodiscard]] std::string text() const {
        json d = doc;
        d["buffers"] = json::array(
            {{{"byteLength", bin_.size()},
              {"uri", "data:application/octet-stream;base64," + base64(bin_)}}});
        return d.dump();
    }

private:
    static std::string base64(const std::vector<std::byte>& data) {
        static constexpr char tbl[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        const auto at = [&](std::size_t k) {
            return k < data.size() ? static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data[k]))
                                   : 0U;
        };
        for (std::size_t i = 0; i < data.size(); i += 3) {
            const std::uint32_t n = (at(i) << 16) | (at(i + 1) << 8) | at(i + 2);
            out += tbl[(n >> 18) & 63];
            out += tbl[(n >> 12) & 63];
            out += i + 1 < data.size() ? tbl[(n >> 6) & 63] : '=';
            out += i + 2 < data.size() ? tbl[n & 63] : '=';
        }
        return out;
    }
    std::vector<std::byte> bin_;
};

// A node's local matrix from its JSON (matrix, or TRS with defaults), computed
// independently of the loader.
inline glm::mat4 local_of(const json& node) {
    if (node.contains("matrix")) {
        glm::mat4 m(1.0F);
        for (int i = 0; i < 16; ++i) m[i / 4][i % 4] = node["matrix"][i].get<float>();
        return m;
    }
    glm::vec3 t(0.0F), s(1.0F);
    glm::quat r(1.0F, 0.0F, 0.0F, 0.0F);
    if (node.contains("translation")) {
        t = {node["translation"][0].get<float>(), node["translation"][1].get<float>(),
             node["translation"][2].get<float>()};
    }
    if (node.contains("rotation")) {
        const json& q = node["rotation"];
        r = glm::quat(q[3].get<float>(), q[0].get<float>(), q[1].get<float>(), q[2].get<float>());
    }
    if (node.contains("scale")) {
        s = {node["scale"][0].get<float>(), node["scale"][1].get<float>(),
             node["scale"][2].get<float>()};
    }
    return glm::translate(glm::mat4(1.0F), t) * glm::mat4_cast(r) * glm::scale(glm::mat4(1.0F), s);
}

// Every node's global transform in the glTF scene (spec: parent global * local).
inline std::vector<glm::mat4> node_globals(const json& doc) {
    const json& nodes = doc["nodes"];
    std::vector<int> parent(nodes.size(), -1);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].contains("children")) {
            for (const json& c : nodes[i]["children"]) parent[c.get<std::size_t>()] = static_cast<int>(i);
        }
    }
    std::vector<glm::mat4> out(nodes.size());
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        glm::mat4 m = local_of(nodes[i]);
        for (int p = parent[i]; p >= 0; p = parent[static_cast<std::size_t>(p)]) {
            m = local_of(nodes[static_cast<std::size_t>(p)]) * m;
        }
        out[i] = m;
    }
    return out;
}

// Spec skinning of a vertex: sum of weight * global(joint) * inverse_bind * p,
// with `globals` the joints' node globals (posed or bind).
inline glm::vec3 spec_skin(const glm::vec3& p, const glm::uvec4& joints, const glm::vec4& weights,
                           const std::vector<int>& joint_nodes,
                           const std::vector<glm::mat4>& inverse_binds,
                           const std::vector<glm::mat4>& globals) {
    glm::vec4 out(0.0F);
    for (int i = 0; i < 4; ++i) {
        if (weights[i] == 0.0F) continue;
        const auto j = static_cast<std::size_t>(joints[i]);
        out += weights[i] * (globals[static_cast<std::size_t>(joint_nodes[j])] *
                             inverse_binds[j] * glm::vec4(p, 1.0F));
    }
    return glm::vec3(out);
}

// A parsed model assembled into a scene with no GPU: primitives keep empty
// mesh handles; skeletons, clips and entities are the loader's own.
struct Assembled {
    std::optional<fastgltf::Asset>  asset;
    engine::asset::AssetManager     assets;
    engine::scene::Scene            scene;
    std::vector<entt::entity>       roots;
};

inline void assemble(const std::string& text, Assembled& out,
                     const std::string& key = "test://model.gltf") {
    auto data = fastgltf::GltfDataBuffer::FromBytes(reinterpret_cast<const std::byte*>(text.data()),
                                                    text.size());
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    auto parsed = g::parse_gltf(data.get(), ".");
    ASSERT_OK(parsed);
    out.asset.emplace(std::move(*parsed));
    g::MeshPrims prims(out.asset->meshes.size());
    for (std::size_t m = 0; m < prims.size(); ++m) {
        for (std::size_t p = 0; p < out.asset->meshes[m].primitives.size(); ++p) {
            g::PrimRef ref;
            ref.mesh_key = key + "#mesh" + std::to_string(m) + ".prim" + std::to_string(p);
            prims[m].push_back(ref);
        }
    }
    auto roots = g::build_model(*out.asset, key, out.assets, out.scene, prims);
    ASSERT_OK(roots);
    out.roots = *roots;
}

// One tick of the systems that pose a model (node animation, transforms,
// skins), as Scene::tick runs them.
inline void tick(engine::scene::Scene& scene, float dt) {
    engine::scene::animation_system(scene.registry(), dt);
}

// The entity instancing glTF node `node`'s (first) primitive.
inline entt::entity mesh_entity(engine::scene::Scene& scene, int node) {
    for (auto [e, src] : scene.registry().view<engine::scene::MeshSource>().each()) {
        if (src.gltf_node == node) return e;
    }
    return entt::null;
}

// The engine's skinned positions of `prim` on entity `e`: what the skinning
// compute pass computes from SkinnedMesh::joint_matrices (world space).
inline std::vector<glm::vec3> engine_skin(const Assembled& m, entt::entity e, std::size_t mesh,
                                          std::size_t prim = 0) {
    const auto& sm = m.scene.registry().get<engine::scene::SkinnedMesh>(e);
    auto data = g::extract_primitive(*m.asset, m.asset->meshes[mesh].primitives[prim]);
    std::vector<glm::vec3> out;
    if (!data) {
        ADD_FAILURE() << data.error().message;
        return out;
    }
    for (std::size_t v = 0; v < data->vertices.size(); ++v) {
        const engine::asset::SkinVertex& s = data->skin[v];
        glm::vec4 p(0.0F);
        for (int i = 0; i < 4; ++i) {
            if (s.weights[i] == 0.0F) continue;
            const auto j = static_cast<std::size_t>(s.joints[i]);
            if (j >= sm.joint_matrices.size()) {
                ADD_FAILURE() << "joint " << j << " past " << sm.joint_matrices.size() << " matrices";
                continue;
            }
            p += s.weights[i] * (sm.joint_matrices[j] * glm::vec4(data->vertices[v].position, 1.0F));
        }
        out.push_back(glm::vec3(p));
    }
    return out;
}

inline void expect_near(const std::vector<glm::vec3>& got, const std::vector<glm::vec3>& want,
                        float tolerance) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        for (int c = 0; c < 3; ++c) {
            EXPECT_NEAR(got[i][c], want[i][c], tolerance) << "vertex " << i << " axis " << c;
        }
    }
}

// ---- Animated models (#302) ------------------------------------------------

inline json quat_json(float deg, glm::vec3 axis) {
    const glm::quat q = glm::angleAxis(glm::radians(deg), glm::normalize(axis));
    return {q.x, q.y, q.z, q.w};
}

// One channel: values at t = 0, 1, 2 (vec3 for translation / scale, quat
// [x, y, z, w] for rotation).
struct Channel {
    int               node = 0;
    std::string       path;
    std::vector<json> keys;
};

struct Clip {
    std::string          name;
    std::vector<Channel> channels;
};

// A further skin: mesh 0 instanced on node `node`, skinned by `joints` (a
// skin of its own), or by skin 0 itself when `share_first` is set.
struct ExtraSkin {
    int              node = 0;
    std::vector<int> joints;
    bool             share_first = false;
};

// A model: `nodes` (node 0 is skinned by `joints` when that is not empty, and
// each of `more_skins` instances mesh 0 with a skin of its own), `roots`, and
// clips.
struct ModelSpec {
    json                   nodes;
    std::vector<int>       roots;
    std::vector<int>       joints;
    std::vector<ExtraSkin> more_skins;
    std::vector<Clip>      clips;
};

struct Built {
    std::string            text;
    json                   doc;
    std::vector<glm::vec3> positions{{0, 0, 0}, {0.5F, 0, 0}, {0, 0.5F, 0}};
    std::vector<glm::uvec4> vjoints;
    std::vector<glm::vec4> weights{{1, 0, 0, 0}, {0.5F, 0.5F, 0, 0}, {1, 0, 0, 0}};
    std::vector<glm::mat4> inverse_binds;
    std::vector<std::vector<glm::mat4>> more_inverse_binds; // per ModelSpec::more_skins
};

inline Built build(const ModelSpec& spec) {
    Builder b;
    Built out;
    b.doc["nodes"] = spec.nodes;
    b.doc["scene"] = 0;
    b.doc["scenes"] = json::array({{{"nodes", spec.roots}}});
    const int pos = b.positions(out.positions);
    if (!spec.joints.empty()) {
        const auto last = static_cast<unsigned>(spec.joints.size() - 1);
        out.vjoints = {{0U, 0U, 0U, 0U}, {0U, last, 0U, 0U}, {last, 0U, 0U, 0U}};
        const std::vector<glm::mat4> bind = node_globals(b.doc);
        for (const int j : spec.joints) {
            out.inverse_binds.push_back(glm::inverse(bind[static_cast<std::size_t>(j)]));
        }
        const int jnt = b.joints(out.vjoints, 5121);
        const int wgt = b.vec4s(out.weights);
        const int ibm = b.mat4s(out.inverse_binds);
        b.doc["meshes"] = json::array(
            {{{"primitives", json::array({{{"attributes",
                                            {{"POSITION", pos}, {"JOINTS_0", jnt}, {"WEIGHTS_0", wgt}}}}})}}});
        b.doc["nodes"][0]["mesh"] = 0;
        b.doc["nodes"][0]["skin"] = 0;
        b.doc["skins"] = json::array({{{"joints", spec.joints}, {"inverseBindMatrices", ibm}}});
        for (const ExtraSkin& extra : spec.more_skins) {
            b.doc["nodes"][extra.node]["mesh"] = 0;
            if (extra.share_first) {
                b.doc["nodes"][extra.node]["skin"] = 0;
                out.more_inverse_binds.push_back(out.inverse_binds);
                continue;
            }
            std::vector<glm::mat4> ibms;
            for (const int j : extra.joints) {
                ibms.push_back(glm::inverse(bind[static_cast<std::size_t>(j)]));
            }
            b.doc["skins"].push_back({{"joints", extra.joints}, {"inverseBindMatrices", b.mat4s(ibms)}});
            b.doc["nodes"][extra.node]["skin"] = b.doc["skins"].size() - 1;
            out.more_inverse_binds.push_back(std::move(ibms));
        }
    } else {
        b.doc["meshes"] =
            json::array({{{"primitives", json::array({{{"attributes", {{"POSITION", pos}}}}})}}});
    }
    if (!spec.clips.empty()) {
        const int input = b.scalars({0.0F, 1.0F, 2.0F});
        json animations = json::array();
        for (const Clip& clip : spec.clips) {
            json samplers = json::array();
            json channels = json::array();
            for (const Channel& ch : clip.channels) {
                std::vector<float> values;
                for (const json& k : ch.keys) {
                    for (const json& v : k) values.push_back(v.get<float>());
                }
                const bool rotation = ch.path == "rotation";
                const int output = b.floats(values, rotation ? "VEC4" : "VEC3", rotation ? 4 : 3);
                samplers.push_back({{"input", input}, {"output", output}});
                channels.push_back({{"sampler", samplers.size() - 1},
                                    {"target", {{"node", ch.node}, {"path", ch.path}}}});
            }
            animations.push_back({{"name", clip.name}, {"samplers", samplers}, {"channels", channels}});
        }
        b.doc["animations"] = animations;
    }
    out.doc = b.doc;
    out.text = b.text();
    return out;
}

// The node JSON with `clip` applied at key `key` (t = key seconds).
inline json posed(const json& doc, const Clip& clip, std::size_t key) {
    json out = doc;
    for (const Channel& ch : clip.channels) out["nodes"][ch.node][ch.path] = ch.keys[key];
    return out;
}

// A character: skinned body (node 0), armature (1) with joints hip (2) and
// head (3); a rigid helmet (4, a mesh) under the head bone, and a rigid
// visor (5) under the helmet that a clip opens.
inline ModelSpec character() {
    ModelSpec c;
    c.nodes = json::array(
        {{{"name", "Body"}},
         {{"name", "Armature"}, {"scale", {0.5, 0.5, 0.5}}, {"children", {2}}},
         {{"name", "Hip"}, {"translation", {0, 1, 0}}, {"children", {3}}},
         {{"name", "Head"}, {"translation", {0, 1, 0}}, {"children", {4}}},
         {{"name", "Helmet"}, {"translation", {0, 0.25, 0}}, {"children", {5}}},
         {{"name", "Visor"}, {"translation", {0, 0, 0.1}}}});
    c.roots = {0, 1};
    c.joints = {2, 3};
    c.clips = {{"nod",
                {{3, "rotation", {quat_json(0, {1, 0, 0}), quat_json(30, {1, 0, 0}), quat_json(60, {1, 0, 0})}},
                 {5, "rotation", {quat_json(0, {1, 0, 0}), quat_json(-45, {1, 0, 0}), quat_json(-90, {1, 0, 0})}}}},
               {"turn",
                {{2, "rotation", {quat_json(0, {0, 1, 0}), quat_json(90, {0, 1, 0}), quat_json(180, {0, 1, 0})}},
                 {1, "translation", {json{0, 0, 0}, json{0, 0, 2}, json{0, 0, 4}}}}}};
    return c;
}

} // namespace quat::test::gltf_model
