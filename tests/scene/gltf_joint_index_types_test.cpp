// JOINTS_0 may be UNSIGNED_BYTE (5121) or UNSIGNED_SHORT (5123); both must
// skin identically (#300), loaded directly and after the cooker, which
// re-emits joint indices as u16 at stride 8 when one exceeds 255.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/cook/gltf_cooker.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "gltf_test_model.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace m = quat::test::gltf_model;
using m::json;

// A skin of `joint_count` joints under a rotated, scaled armature (joint i at
// x = 0.01 * i), and a 6-vertex mesh weighting the highest joints.
struct Model {
    std::string             text;
    json                    doc;
    std::vector<glm::vec3>  positions;
    std::vector<glm::uvec4> joints;
    std::vector<glm::vec4>  weights;
    std::vector<glm::mat4>  inverse_binds;
    std::vector<int>        joint_nodes;
};

Model make(std::size_t joint_count, int joint_type) {
    m::Builder b;
    json nodes = json::array();
    nodes.push_back({{"name", "Body"}, {"translation", {0, 3, 0}}, {"mesh", 0}, {"skin", 0}});
    json armature_children = json::array();
    for (std::size_t i = 0; i < joint_count; ++i) armature_children.push_back(2 + i);
    nodes.push_back({{"name", "Armature"},
                     {"rotation", {-0.70710678, 0, 0, 0.70710678}},
                     {"scale", {2, 2, 2}},
                     {"children", armature_children}});
    Model out;
    for (std::size_t i = 0; i < joint_count; ++i) {
        nodes.push_back({{"name", "j" + std::to_string(i)},
                         {"translation", {0.01 * static_cast<double>(i), 0.5, 0}}});
        out.joint_nodes.push_back(static_cast<int>(2 + i));
    }
    b.doc["nodes"] = nodes;
    b.doc["scene"] = 0;
    b.doc["scenes"] = json::array({{{"nodes", {0, 1}}}});
    const std::vector<glm::mat4> bind = m::node_globals(b.doc);
    for (const int n : out.joint_nodes) {
        out.inverse_binds.push_back(glm::inverse(bind[static_cast<std::size_t>(n)]));
    }
    // The nodes' rest pose differs from the bind pose per joint, so every
    // joint moves its vertices differently and a wrong index shows.
    for (std::size_t i = 0; i < joint_count; ++i) {
        const double f = static_cast<double>(i);
        b.doc["nodes"][2 + i]["translation"] = {0.01 * f, 0.5 + 0.003 * f, 0.002 * f};
        const glm::quat q = glm::angleAxis(0.2F + 0.01F * static_cast<float>(i), glm::vec3(0, 1, 0));
        b.doc["nodes"][2 + i]["rotation"] = {q.x, q.y, q.z, q.w};
    }
    const auto hi = static_cast<unsigned>(joint_count - 1);
    const unsigned mid = hi / 2;
    out.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0.5F}, {2, 0, 0.25F}, {0, 2, -0.5F}};
    out.joints = {{hi, 0, 0, 0}, {hi, mid, 0, 0}, {mid, 0, 0, 0},
                  {0, hi, mid, 0}, {hi, 0, 0, 0}, {mid, hi, 0, 0}};
    out.weights = {{1, 0, 0, 0}, {0.75F, 0.25F, 0, 0}, {1, 0, 0, 0},
                   {0.25F, 0.5F, 0.25F, 0}, {1, 0, 0, 0}, {0.5F, 0.5F, 0, 0}};
    const int pos = b.positions(out.positions);
    const int jnt = b.joints(out.joints, joint_type);
    const int wgt = b.vec4s(out.weights);
    const int ibm = b.mat4s(out.inverse_binds);
    b.doc["meshes"] = json::array(
        {{{"primitives",
           json::array({{{"attributes", {{"POSITION", pos}, {"JOINTS_0", jnt}, {"WEIGHTS_0", wgt}}}}})}}});
    b.doc["skins"] = json::array({{{"joints", out.joint_nodes}, {"inverseBindMatrices", ibm}}});
    out.doc = b.doc;
    out.text = b.text();
    return out;
}

// The spec's skinned positions in the model's rest pose.
std::vector<glm::vec3> spec(const Model& model) {
    const std::vector<glm::mat4> globals = m::node_globals(model.doc);
    std::vector<glm::vec3> out;
    for (std::size_t v = 0; v < model.positions.size(); ++v) {
        out.push_back(m::spec_skin(model.positions[v], model.joints[v], model.weights[v],
                                   model.joint_nodes, model.inverse_binds, globals));
    }
    return out;
}

std::vector<glm::vec3> engine_positions(const Model& model) {
    m::Assembled a;
    m::assemble(model.text, a);
    if (::testing::Test::HasFatalFailure()) return {};
    const entt::entity e = m::mesh_entity(a.scene, 0);
    if (e == entt::null) {
        ADD_FAILURE() << "no mesh entity";
        return {};
    }
    m::tick(a.scene, 0.0F);
    return m::engine_skin(a, e, 0);
}

TEST(GltfJointIndexTypes, UnsignedShortSkinsLikeUnsignedByte) {
    const Model u8 = make(4, 5121);
    const Model u16 = make(4, 5123);
    const std::vector<glm::vec3> a = engine_positions(u8);
    const std::vector<glm::vec3> b = engine_positions(u16);
    m::expect_near(a, spec(u8), 1e-4F);
    m::expect_near(b, a, 0.0F);
}

TEST(GltfJointIndexTypes, UnsignedShortReachesJointsPast255) {
    const Model u16 = make(300, 5123);
    m::expect_near(engine_positions(u16), spec(u16), 1e-4F);
}

// The cooked file's JOINTS_0 component type and per-vertex influences, keyed
// by position (the cooker reorders vertices).
struct Cooked {
    int component_type = 0;
    std::map<std::tuple<int, int, int>, engine::asset::SkinVertex> skin;
};

std::tuple<int, int, int> key(const glm::vec3& p) {
    return {static_cast<int>(std::lround(p.x * 1000)), static_cast<int>(std::lround(p.y * 1000)),
            static_cast<int>(std::lround(p.z * 1000))};
}

void cook(const Model& model, Cooked& out) {
    quat::test::TempDir dir("joint-types");
    const std::filesystem::path src = dir.path() / "skin.gltf";
    const std::filesystem::path dst = dir.path() / "skin.glb";
    std::ofstream(src) << model.text;
    engine::cook::CookOptions options;
    options.textures.threads = 1;
    ASSERT_OK(engine::cook::cook_gltf(src, dst, options));

    auto data = fastgltf::GltfDataBuffer::FromPath(dst);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    auto parsed = m::g::parse_gltf(data.get(), dir.path());
    ASSERT_OK(parsed);
    const fastgltf::Primitive& prim = parsed->meshes[0].primitives[0];
    const auto* joints = prim.findAttribute("JOINTS_0");
    ASSERT_NE(joints, prim.attributes.cend());
    out.component_type =
        static_cast<int>(fastgltf::getGLComponentType(parsed->accessors[joints->accessorIndex].componentType));
    auto mesh = m::g::extract_primitive(*parsed, prim);
    ASSERT_OK(mesh);
    ASSERT_EQ(mesh->skin.size(), mesh->vertices.size());
    for (std::size_t v = 0; v < mesh->vertices.size(); ++v) {
        out.skin[key(mesh->vertices[v].position)] = mesh->skin[v];
    }
}

void expect_same_influences(const Model& model, const Cooked& cooked) {
    ASSERT_EQ(cooked.skin.size(), model.positions.size());
    for (std::size_t v = 0; v < model.positions.size(); ++v) {
        const auto it = cooked.skin.find(key(model.positions[v]));
        ASSERT_NE(it, cooked.skin.end()) << "vertex " << v;
        for (int c = 0; c < 4; ++c) {
            // Quantised weights: 8-bit normalised. A zero weight's index is
            // irrelevant (and the cooker may keep it as is).
            EXPECT_NEAR(it->second.weights[c], model.weights[v][c], 1.0F / 255.0F);
            if (model.weights[v][c] > 0.0F) {
                EXPECT_EQ(it->second.joints[c], model.joints[v][c]) << "vertex " << v << " slot " << c;
            }
        }
    }
}

TEST(GltfJointIndexTypes, CookerKeepsUnsignedShortIndicesPast255) {
    const Model u16 = make(300, 5123);
    Cooked cooked;
    ASSERT_NO_FATAL_FAILURE(cook(u16, cooked));
    EXPECT_EQ(cooked.component_type, 5123);
    expect_same_influences(u16, cooked);
}

TEST(GltfJointIndexTypes, CookerNarrowsSmallUnsignedShortIndicesToBytes) {
    const Model u16 = make(4, 5123);
    Cooked cooked;
    ASSERT_NO_FATAL_FAILURE(cook(u16, cooked));
    EXPECT_EQ(cooked.component_type, 5121);
    expect_same_influences(u16, cooked);
}

} // namespace
