// FBX import (#338): a skinned character with two clips converts to a GLB
// that the engine's loader reads as a five-joint skeleton, two clips and a
// skinned mesh; sampled poses match the expected joint transforms, and the
// five-influence vertices keep their four strongest weights, renormalised.

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include "cook/fbx_fixtures.hpp"
#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/cook/fbx_import.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "scene/gltf/internal.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
using engine::animation::AnimClipAsset;
using engine::animation::AnimPath;
using engine::animation::SkeletonAsset;
using engine::scene::GltfLoader;

struct Converted {
    quat::test::TempDir        dir{"fbx-skinned"};
    fs::path                   glb;
    engine::cook::FbxReport    report;
};

void convert(Converted& c) {
    const fs::path fbx = c.dir.path() / "character.fbx";
    fbx_fixture::write_text(fbx, fbx_fixture::skinned_character());
    c.glb = c.dir.path() / "character.glb";
    auto r = engine::cook::convert_fbx(fbx, c.glb);
    ASSERT_OK(r);
    c.report = std::move(*r);
}

// The skeleton's local matrices with `clip` sampled at `t`.
std::vector<glm::mat4> pose(const SkeletonAsset& s, const AnimClipAsset& clip, float t) {
    std::vector<glm::vec3> tr(s.joint_count());
    std::vector<glm::quat> rot(s.joint_count());
    std::vector<glm::vec3> sc(s.joint_count());
    for (std::size_t j = 0; j < s.joint_count(); ++j) {
        tr[j] = s.joints[j].translation;
        rot[j] = s.joints[j].rotation;
        sc[j] = s.joints[j].scale;
    }
    for (const auto& ch : clip.channels) {
        for (std::size_t j = 0; j < s.joint_count(); ++j) {
            if (s.joints[j].node != ch.target_node) continue;
            const auto& smp = clip.samplers[ch.sampler];
            if (ch.path == AnimPath::translation) tr[j] = smp.sample_vec3(t);
            if (ch.path == AnimPath::rotation) rot[j] = smp.sample_quat(t);
            if (ch.path == AnimPath::scale) sc[j] = smp.sample_vec3(t);
        }
    }
    std::vector<glm::mat4> local(s.joint_count());
    for (std::size_t j = 0; j < s.joint_count(); ++j) {
        local[j] = glm::translate(glm::mat4(1.0F), tr[j]) * glm::mat4_cast(rot[j]) *
                   glm::scale(glm::mat4(1.0F), sc[j]);
    }
    return local;
}

std::size_t joint(const SkeletonAsset& s, const std::string& name) {
    for (std::size_t j = 0; j < s.joint_count(); ++j) {
        if (s.joints[j].name == name) return j;
    }
    ADD_FAILURE() << "no joint " << name;
    return 0;
}

const AnimClipAsset& clip(const std::vector<AnimClipAsset>& clips, const std::string& name) {
    for (const auto& c : clips) {
        if (c.name == name) return c;
    }
    ADD_FAILURE() << "no clip " << name;
    return clips.front();
}

void expect_near(const glm::vec3& got, const glm::vec3& want, float tol = 1e-4F) {
    EXPECT_NEAR(got.x, want.x, tol);
    EXPECT_NEAR(got.y, want.y, tol);
    EXPECT_NEAR(got.z, want.z, tol);
}

TEST(FbxImport, SkinnedCharacterReport) {
    Converted c;
    ASSERT_NO_FATAL_FAILURE(convert(c));
    ASSERT_EQ(c.report.meshes.size(), 1U);
    EXPECT_TRUE(c.report.meshes[0].skinned);
    EXPECT_EQ(c.report.meshes[0].triangles, 6U);
    EXPECT_EQ(c.report.meshes[0].uv_sets, 1U);
    ASSERT_EQ(c.report.skins.size(), 1U);
    EXPECT_EQ(c.report.skins[0].joints, 5U);
    EXPECT_EQ(c.report.skins[0].max_influences, 5U);
    EXPECT_EQ(c.report.skins[0].reduced_vertices, 2U);
    ASSERT_EQ(c.report.clips.size(), 2U);
    EXPECT_FALSE(c.report.axes_converted);
    EXPECT_FALSE(c.report.units_converted);
    // The influence cut and the Lambert approximation are reported.
    const auto has = [&](std::string_view s) {
        return std::any_of(c.report.notes.begin(), c.report.notes.end(),
                           [&](const std::string& n) { return n.find(s) != std::string::npos; });
    };
    EXPECT_TRUE(has("more than 4 bone influences"));
    EXPECT_TRUE(has("Lambert approximated"));
}

TEST(FbxImport, SkinnedCharacterBindPose) {
    Converted c;
    ASSERT_NO_FATAL_FAILURE(convert(c));
    auto skeletons = GltfLoader::load_skeletons(c.glb);
    ASSERT_OK(skeletons);
    ASSERT_EQ(skeletons->size(), 1U);
    const SkeletonAsset& s = skeletons->front();
    ASSERT_EQ(s.joint_count(), 5U);
    const auto world = engine::animation::compute_bind_world(s);
    for (std::size_t b = 0; b < fbx_fixture::k_bones.size(); ++b) {
        const std::size_t j = joint(s, fbx_fixture::k_bones[b].name);
        const int parent = fbx_fixture::k_bones[b].parent;
        if (parent >= 0) {
            EXPECT_EQ(s.joints[j].parent,
                      static_cast<int>(joint(s, fbx_fixture::k_bones[static_cast<std::size_t>(parent)].name)));
        }
        expect_near(glm::vec3(world[j][3]), {0.0F, static_cast<float>(fbx_fixture::k_bone_height[b]), 0.0F});
        // joint_world * inverse_bind is the mesh's bind transform (identity).
        const glm::mat4 skin = world[j] * s.joints[j].inverse_bind;
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                EXPECT_NEAR(skin[col][row], col == row ? 1.0F : 0.0F, 1e-5F);
            }
        }
    }
}

TEST(FbxImport, SkinnedCharacterClipsMatchExpectedJoints) {
    Converted c;
    ASSERT_NO_FATAL_FAILURE(convert(c));
    auto skeletons = GltfLoader::load_skeletons(c.glb);
    ASSERT_OK(skeletons);
    auto clips = GltfLoader::load_animations(c.glb);
    ASSERT_OK(clips);
    ASSERT_EQ(clips->size(), 2U);
    const SkeletonAsset& s = skeletons->front();
    const AnimClipAsset& walk = clip(*clips, "Walk");
    const AnimClipAsset& wave = clip(*clips, "Wave");
    EXPECT_NEAR(walk.duration, 1.0F, 1e-3F);
    EXPECT_NEAR(wave.duration, 2.0F, 1e-3F);

    // Walk at 0.5 s: the spine is turned 15 degrees about Z, so the chest
    // (0.5 m above it) swings to -x.
    const float a = 15.0F * std::numbers::pi_v<float> / 180.0F;
    auto world = engine::animation::compute_world_matrices(s, pose(s, walk, 0.5F));
    expect_near(glm::vec3(world[joint(s, "spine")][3]), {0.0F, 1.5F, 0.0F});
    expect_near(glm::vec3(world[joint(s, "chest")][3]), {-0.5F * std::sin(a), 1.5F + 0.5F * std::cos(a), 0.0F});
    // The head follows: spine + R * (0, 1.0, 0).
    expect_near(glm::vec3(world[joint(s, "head")][3]), {-1.0F * std::sin(a), 1.5F + 1.0F * std::cos(a), 0.0F});

    // Wave at its end (2 s): the chest is turned 90 degrees about X, so the
    // neck (0.3 m above it) points along +z.
    world = engine::animation::compute_world_matrices(s, pose(s, wave, 2.0F));
    expect_near(glm::vec3(world[joint(s, "chest")][3]), {0.0F, 2.0F, 0.0F});
    expect_near(glm::vec3(world[joint(s, "neck")][3]), {0.0F, 2.0F, 0.3F});
    expect_near(glm::vec3(world[joint(s, "head")][3]), {0.0F, 2.0F, 0.5F});
    // Halfway (1 s): 45 degrees.
    world = engine::animation::compute_world_matrices(s, pose(s, wave, 1.0F));
    const float h = 0.3F * std::numbers::sqrt2_v<float> / 2.0F;
    expect_near(glm::vec3(world[joint(s, "neck")][3]), {0.0F, 2.0F + h, h}, 2e-3F);
}

TEST(FbxImport, SkinWeightsKeepTheFourStrongest) {
    Converted c;
    ASSERT_NO_FATAL_FAILURE(convert(c));
    auto skeletons = GltfLoader::load_skeletons(c.glb);
    ASSERT_OK(skeletons);
    const SkeletonAsset& s = skeletons->front();
    // The skinned primitive as the runtime extracts it (instantiate path).
    auto data = fastgltf::GltfDataBuffer::FromPath(c.glb);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    auto asset = engine::scene::gltf_detail::parse_gltf(data.get(), c.dir.path());
    ASSERT_OK(asset);
    ASSERT_EQ(asset->meshes.size(), 1U);
    auto mesh = engine::scene::gltf_detail::extract_primitive(*asset, asset->meshes[0].primitives[0]);
    ASSERT_OK(mesh);
    ASSERT_EQ(mesh->skin.size(), mesh->vertices.size());
    std::size_t top = 0;
    for (std::size_t v = 0; v < mesh->vertices.size(); ++v) {
        const auto& sv = mesh->skin[v];
        EXPECT_NEAR(sv.weights.x + sv.weights.y + sv.weights.z + sv.weights.w, 1.0F, 1e-5F);
        if (mesh->vertices[v].position.y < 2.4F) continue;
        ++top;
        // head .40, neck .25, chest .15, spine .12 of 0.92; hips dropped.
        std::map<std::string, float> by_joint;
        for (int k = 0; k < 4; ++k) by_joint[s.joints[sv.joints[k]].name] += sv.weights[k];
        EXPECT_NEAR(by_joint["head"], 0.40F / 0.92F, 1e-4F);
        EXPECT_NEAR(by_joint["neck"], 0.25F / 0.92F, 1e-4F);
        EXPECT_NEAR(by_joint["chest"], 0.15F / 0.92F, 1e-4F);
        EXPECT_NEAR(by_joint["spine"], 0.12F / 0.92F, 1e-4F);
        EXPECT_EQ(by_joint.count("hips") > 0 ? by_joint["hips"] : 0.0F, 0.0F);
    }
    EXPECT_EQ(top, 2U);
}

// A Z-up centimetre character (the common store-pack export): axes and units
// are applied once, consistently, to the vertices, the inverse bind matrices
// and the baked keys.
TEST(FbxImport, ZUpCentimetreSkinnedCharacter) {
    quat::test::TempDir dir("fbx-zup-skinned");
    const fs::path fbx = dir.path() / "character.fbx";
    fbx_fixture::write_text(fbx, fbx_fixture::z_up_centimetre_character());
    const fs::path glb = dir.path() / "character.glb";
    auto report = engine::cook::convert_fbx(fbx, glb);
    ASSERT_OK(report);
    EXPECT_TRUE(report->axes_converted);
    EXPECT_TRUE(report->units_converted);
    auto skeletons = GltfLoader::load_skeletons(glb);
    ASSERT_OK(skeletons);
    ASSERT_EQ(skeletons->size(), 1U);
    const SkeletonAsset& s = skeletons->front();
    ASSERT_EQ(s.joint_count(), 5U);

    // The skinned primitive as the runtime extracts it. glTF skins with
    // sum(w * joint_world * inverse_bind) * v and ignores the mesh node, so
    // that product is what must come out in metres, +Y up (the axis change
    // may sit in the inverse bind matrices rather than the vertices).
    auto data = fastgltf::GltfDataBuffer::FromPath(glb);
    ASSERT_EQ(data.error(), fastgltf::Error::None);
    auto asset = engine::scene::gltf_detail::parse_gltf(data.get(), dir.path());
    ASSERT_OK(asset);
    auto mesh = engine::scene::gltf_detail::extract_primitive(*asset, asset->meshes[0].primitives[0]);
    ASSERT_OK(mesh);
    ASSERT_EQ(mesh->skin.size(), mesh->vertices.size());
    const auto skinned = [&](const std::vector<glm::mat4>& world) {
        std::vector<glm::vec3> out;
        for (std::size_t v = 0; v < mesh->vertices.size(); ++v) {
            glm::mat4 m(0.0F);
            for (int k = 0; k < 4; ++k) {
                const auto j = static_cast<std::size_t>(mesh->skin[v].joints[k]);
                m += mesh->skin[v].weights[k] * (world[j] * s.joints[j].inverse_bind);
            }
            out.emplace_back(m * glm::vec4(mesh->vertices[v].position, 1.0F));
        }
        std::sort(out.begin(), out.end(), [](const glm::vec3& a, const glm::vec3& b) {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        });
        return out;
    };
    // Each row, as (x, y) in metres; z stays 0.
    const auto expect_rows = [](const std::vector<glm::vec3>& got, const std::array<float, 4>& rows) {
        ASSERT_EQ(got.size(), 8U);
        for (std::size_t i = 0; i < got.size(); ++i) {
            expect_near(got[i], {i % 2 == 0 ? -0.2F : 0.2F, rows[i / 2], 0.0F});
        }
    };

    // Bind: the bones stand along +Y in metres, and the mesh is bound where
    // it stands.
    const auto bind = engine::animation::compute_bind_world(s);
    for (std::size_t b = 0; b < fbx_fixture::k_bones.size(); ++b) {
        const std::size_t j = joint(s, fbx_fixture::k_bones[b].name);
        expect_near(glm::vec3(bind[j][3]), {0.0F, static_cast<float>(fbx_fixture::k_bone_height[b]), 0.0F});
    }
    expect_rows(skinned(bind), {1.0F, 1.5F, 2.0F, 2.5F});

    auto clips = GltfLoader::load_animations(glb);
    ASSERT_OK(clips);
    ASSERT_EQ(clips->size(), 2U);
    // Rest pose sampled from a clip matches the bind pose.
    const AnimClipAsset& move = clip(*clips, "Move");
    expect_rows(skinned(engine::animation::compute_world_matrices(s, pose(s, move, 0.0F))),
                {1.0F, 1.5F, 2.0F, 2.5F});
    // Move at its end: the hips rose 100 cm, which is 1.0 m, and the whole
    // rigidly skinned column with them.
    expect_rows(skinned(engine::animation::compute_world_matrices(s, pose(s, move, 1.0F))),
                {2.0F, 2.5F, 3.0F, 3.5F});
    auto world = engine::animation::compute_world_matrices(s, pose(s, move, 1.0F));
    expect_near(glm::vec3(world[joint(s, "hips")][3]), {0.0F, 2.0F, 0.0F});
    expect_near(glm::vec3(world[joint(s, "head")][3]), {0.0F, 3.5F, 0.0F});
    // Halfway: 1.5 m.
    world = engine::animation::compute_world_matrices(s, pose(s, move, 0.5F));
    expect_near(glm::vec3(world[joint(s, "hips")][3]), {0.0F, 1.5F, 0.0F});
    // Nod at its end: the chest turned 90 degrees about X; the file's +Z
    // (up) neck offset, 30 cm, now points along the file's -Y, which is the
    // engine's +Z.
    world = engine::animation::compute_world_matrices(s, pose(s, clip(*clips, "Nod"), 2.0F));
    expect_near(glm::vec3(world[joint(s, "chest")][3]), {0.0F, 2.0F, 0.0F});
    expect_near(glm::vec3(world[joint(s, "neck")][3]), {0.0F, 2.0F, 0.3F});
}

} // namespace
