// FBX import (#338): a Z-up centimetre file lands in the engine's space
// (metres, +Y up), and the report says what changed. Positions are checked
// in world space through the glTF node hierarchy.

#include <algorithm>

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <gtest/gtest.h>

#include "cook/fbx_fixtures.hpp"
#include "engine/cook/fbx_import.hpp"
#include "scene/gltf/gltf_io.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace gltf = engine::scene::gltf_detail;

glm::mat4 to_glm(const fastgltf::math::fmat4x4& m) {
    glm::mat4 out;
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) out[c][r] = m[static_cast<std::size_t>(c)][static_cast<std::size_t>(r)];
    }
    return out;
}

void expect_near(const glm::vec3& got, const glm::vec3& want) {
    EXPECT_NEAR(got.x, want.x, 1e-4F);
    EXPECT_NEAR(got.y, want.y, 1e-4F);
    EXPECT_NEAR(got.z, want.z, 1e-4F);
}

TEST(FbxImport, ZUpCentimetresBecomeYUpMetres) {
    quat::test::TempDir dir("fbx-space");
    const fs::path fbx = dir.path() / "tri.fbx";
    fbx_fixture::write_text(fbx, fbx_fixture::z_up_centimetres());
    const fs::path glb = dir.path() / "tri.glb";
    auto report = engine::cook::convert_fbx(fbx, glb);
    ASSERT_OK(report);
    EXPECT_EQ(report->source_up_axis, "+Z");
    EXPECT_NEAR(report->source_unit_meters, 0.01, 1e-9);
    EXPECT_TRUE(report->axes_converted);
    EXPECT_TRUE(report->units_converted);
    const auto has = [&](std::string_view s) {
        return std::any_of(report->notes.begin(), report->notes.end(),
                           [&](const std::string& n) { return n.find(s) != std::string::npos; });
    };
    EXPECT_TRUE(has("centimetres converted to metres"));
    EXPECT_TRUE(has("converted to +Y up"));

    auto data = fastgltf::GltfDataBuffer::FromPath(glb);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    auto asset = gltf::parse_gltf(data.get(), dir.path());
    ASSERT_OK(asset);
    // World positions of every mesh vertex and of the marker node.
    std::vector<glm::vec3> world;
    std::optional<glm::vec3> marker;
    fastgltf::iterateSceneNodes(*asset, 0, fastgltf::math::fmat4x4(),
                                [&](fastgltf::Node& node, fastgltf::math::fmat4x4 m) {
                                    const glm::mat4 xf = to_glm(m);
                                    if (node.name == "Marker") marker = glm::vec3(xf[3]);
                                    if (!node.meshIndex) return;
                                    const auto& prim = asset->meshes[*node.meshIndex].primitives[0];
                                    const auto& pos = asset->accessors[prim.findAttribute("POSITION")->accessorIndex];
                                    fastgltf::iterateAccessor<fastgltf::math::fvec3>(
                                        *asset, pos, [&](fastgltf::math::fvec3 v) {
                                            world.push_back(glm::vec3(xf * glm::vec4(v.x(), v.y(), v.z(), 1.0F)));
                                        });
                                });
    // The node offset (10, 20, 30) cm and the vertices (0,0,0), (100,0,0),
    // (0,0,100) cm, Z up -> Y up: file (x, y, z) -> engine (x, z, -y), in metres.
    ASSERT_EQ(world.size(), 3U);
    std::sort(world.begin(), world.end(), [](const glm::vec3& a, const glm::vec3& b) {
        return a.x != b.x ? a.x < b.x : a.y < b.y;
    });
    expect_near(world[0], {0.1F, 0.3F, -0.2F});
    expect_near(world[1], {0.1F, 1.3F, -0.2F});
    expect_near(world[2], {1.1F, 0.3F, -0.2F});
    ASSERT_TRUE(marker.has_value());
    expect_near(*marker, {0.0F, 0.5F, 0.0F});
}

TEST(FbxImport, InspectDescribesWithoutWriting) {
    quat::test::TempDir dir("fbx-inspect");
    const fs::path fbx = dir.path() / "character.fbx";
    fbx_fixture::write_text(fbx, fbx_fixture::skinned_character());
    auto report = engine::cook::inspect_fbx(fbx);
    ASSERT_OK(report);
    ASSERT_EQ(report->meshes.size(), 1U);
    EXPECT_TRUE(report->meshes[0].skinned);
    ASSERT_EQ(report->skins.size(), 1U);
    EXPECT_EQ(report->skins[0].joints, 5U);
    ASSERT_EQ(report->clips.size(), 2U);
    EXPECT_EQ(report->clips[0].name, "Walk");
    EXPECT_EQ(report->clips[1].name, "Wave");
    EXPECT_NEAR(report->clips[1].seconds, 2.0, 1e-3);
    EXPECT_EQ(report->clips[1].nodes, 1U);
    // The JSON form carries the same.
    const std::string json = engine::cook::fbx_report_json(*report);
    EXPECT_NE(json.find("\"Wave\""), std::string::npos);
    EXPECT_FALSE(fs::exists(dir.path() / "character.glb"));
}

} // namespace
