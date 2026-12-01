// Morph targets load (#302, glTF 2.0 3.7.2.2): a primitive's deltas are kept
// sparse and grouped by vertex for the morph pass, each target's POSITION
// deltas are bounded, and malformed targets are rejected by validate_asset
// before anything reads them (glTF files are untrusted input).

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "gltf_test_model.hpp"

namespace {

namespace m = quat::test::gltf_model;
namespace g = engine::scene::gltf_detail;
using m::json;

// A triangle (non-indexed) with two morph targets; `edit` adjusts the document
// before it is serialised.
template <typename Edit>
std::string triangle(Edit&& edit) {
    m::Builder b;
    const int pos = b.positions({{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
    const int t0 = b.positions({{0, 0, 0}, {0, 1, 0}, {0, 0, 0}});
    const int t1p = b.positions({{1, 0, 0}, {0, 0, 0}, {0, 0, 0}});
    const int t1n = b.positions({{0, 0, 0}, {0, 0, 0}, {0, 0, 1}});
    b.doc["meshes"] = json::array(
        {{{"primitives", json::array({{{"attributes", {{"POSITION", pos}}},
                                       {"targets", json::array({{{"POSITION", t0}},
                                                                {{"POSITION", t1p}, {"NORMAL", t1n}}})}}})},
          {"weights", {0.25, 0.5}}}});
    b.doc["nodes"] = json::array({{{"name", "Blob"}, {"mesh", 0}}});
    b.doc["scene"] = 0;
    b.doc["scenes"] = json::array({{{"nodes", {0}}}});
    edit(b);
    return b.text();
}

std::string triangle() {
    return triangle([](m::Builder&) {});
}

[[nodiscard]] std::expected<fastgltf::Asset, engine::core::Error> parse(const std::string& text) {
    auto data = fastgltf::GltfDataBuffer::FromBytes(reinterpret_cast<const std::byte*>(text.data()),
                                                    text.size());
    if (data.error() != fastgltf::Error::None) {
        return std::unexpected(engine::core::Error{"wrap failed"});
    }
    return g::parse_gltf(data.get(), ".");
}

// `needle` empty: any error (fastgltf rejects some defects while parsing).
void expect_rejected(const std::string& text, const std::string& needle) {
    auto asset = parse(text);
    ASSERT_FALSE(asset) << "accepted; expected an error naming '" << needle << "'";
    EXPECT_NE(asset.error().message.find(needle), std::string::npos)
        << "wanted '" << needle << "', got: " << asset.error().message;
}

TEST(GltfMorphTargets, DeltasAreSparseAndGroupedByVertex) {
    auto asset = parse(triangle());
    ASSERT_TRUE(asset) << asset.error().message;
    auto data = g::extract_primitive(*asset, asset->meshes[0].primitives[0]);
    ASSERT_TRUE(data) << data.error().message;

    EXPECT_EQ(data->morph_target_count, 2U);
    ASSERT_EQ(data->morph_offsets, (std::vector<std::uint32_t>{0, 1, 2, 3}));
    ASSERT_EQ(data->morph_deltas.size(), 3U) << "zero deltas are not stored";
    // Vertex 0: target 1 moves it +x. Vertex 1: target 0 moves it +y.
    // Vertex 2: target 1 turns its normal.
    EXPECT_EQ(data->morph_deltas[0].target, 1U);
    EXPECT_EQ(data->morph_deltas[0].position, glm::vec3(1, 0, 0));
    EXPECT_EQ(data->morph_deltas[1].target, 0U);
    EXPECT_EQ(data->morph_deltas[1].position, glm::vec3(0, 1, 0));
    EXPECT_EQ(data->morph_deltas[2].target, 1U);
    EXPECT_EQ(data->morph_deltas[2].position, glm::vec3(0));
    EXPECT_EQ(data->morph_deltas[2].normal, glm::vec3(0, 0, 1));

    ASSERT_EQ(data->morph_target_bounds.size(), 2U);
    EXPECT_EQ(data->morph_target_bounds[0].min, glm::vec3(0));
    EXPECT_EQ(data->morph_target_bounds[0].max, glm::vec3(0, 1, 0));
    EXPECT_EQ(data->morph_target_bounds[1].max, glm::vec3(1, 0, 0));
}

TEST(GltfMorphTargets, PrimitivesWithoutTargetsStoreNone) {
    auto asset = parse(triangle([](m::Builder& b) { b.doc["meshes"][0]["primitives"][0].erase("targets");
                                                    b.doc["meshes"][0].erase("weights"); }));
    ASSERT_TRUE(asset) << asset.error().message;
    auto data = g::extract_primitive(*asset, asset->meshes[0].primitives[0]);
    ASSERT_TRUE(data);
    EXPECT_EQ(data->morph_target_count, 0U);
    EXPECT_TRUE(data->morph_offsets.empty());
    EXPECT_TRUE(data->morph_deltas.empty());
}

TEST(GltfMorphTargets, MalformedTargetsAreRejected) {
    // A target delta accessor with a different count from POSITION.
    expect_rejected(triangle([](m::Builder& b) {
                        const int two = b.positions({{0, 0, 0}, {1, 0, 0}});
                        b.doc["meshes"][0]["primitives"][0]["targets"][0]["POSITION"] = two;
                    }),
                    "count differs from POSITION");
    // An out-of-range accessor (fastgltf already refuses it while parsing).
    expect_rejected(triangle([](m::Builder& b) {
                        b.doc["meshes"][0]["primitives"][0]["targets"][1]["NORMAL"] = 99;
                    }),
                    "");
    // A VEC4 delta (an element read as VEC3 would misplace every value).
    expect_rejected(triangle([](m::Builder& b) {
                        const int v4 = b.vec4s({{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}});
                        b.doc["meshes"][0]["primitives"][0]["targets"][0]["POSITION"] = v4;
                    }),
                    "is not VEC3 float");
    // Primitives of one mesh with different target counts.
    expect_rejected(triangle([](m::Builder& b) {
                        json second = b.doc["meshes"][0]["primitives"][0];
                        second["targets"].erase(1);
                        b.doc["meshes"][0]["primitives"].push_back(second);
                    }),
                    "morph targets, primitive 0 has 2");
    // Default weights that do not match the targets, on the mesh or a node.
    expect_rejected(triangle([](m::Builder& b) { b.doc["meshes"][0]["weights"] = {1.0}; }),
                    "1 default weights for 2 morph targets");
    // fastgltf already refuses a node whose weights disagree with its mesh
    // (validate_asset checks it again, in case a parser version does not).
    expect_rejected(triangle([](m::Builder& b) { b.doc["nodes"][0]["weights"] = {1, 0, 0}; }), "");
}

TEST(GltfMorphTargets, NonFiniteDeltasFailTheirPrimitive) {
    auto asset = parse(triangle([](m::Builder& b) {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const int bad = b.floats({0, 0, 0, nan, 0, 0, 0, 0, 0}, "VEC3", 3);
        b.doc["meshes"][0]["primitives"][0]["targets"][0]["POSITION"] = bad;
    }));
    ASSERT_TRUE(asset) << asset.error().message;
    auto data = g::extract_primitive(*asset, asset->meshes[0].primitives[0]);
    ASSERT_FALSE(data);
    EXPECT_NE(data.error().message.find("non-finite"), std::string::npos);
}

} // namespace
