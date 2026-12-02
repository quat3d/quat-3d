// animation.pose on a spawned glTF (#333 review): the skin's joints are
// entities, the joints sit under an armature node with a scale, and the
// skinned mesh node has its own offset, which glTF ignores for skinning.
// World poses match the joint entities; a root joint in local space carries
// the armature (it is relative to the model frame, not the mesh node).

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "engine/asset/asset_manager.hpp"
#include "engine/scene/animation_system.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "remote/world_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

using quat::test::Json;
namespace s = engine::scene;

std::string base64(const std::byte* data, std::size_t size) {
    static constexpr char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    const auto at = [&](std::size_t k) {
        return k < size ? static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data[k])) : 0U;
    };
    for (std::size_t i = 0; i < size; i += 3) {
        const std::uint32_t n = (at(i) << 16) | (at(i + 1) << 8) | at(i + 2);
        out += tbl[(n >> 18) & 63];
        out += tbl[(n >> 12) & 63];
        out += i + 1 < size ? tbl[(n >> 6) & 63] : '=';
        out += i + 2 < size ? tbl[n & 63] : '=';
    }
    return out;
}

// "body" (skinned triangle, offset 3 along z) and "Armature" (scale 2) ->
// "bone_root" (1 up) -> "bone_tip" (0.5 up). Inverse binds default to
// identity. A one-key clip holds bone_tip in place: with a clip the model
// gets one root entity carrying its Animator, as spawned rigs do.
std::string armature_model() {
    constexpr std::size_t kPos = 36, kJoints = 12, kWeights = 48, kTime = 4, kKey = 12;
    std::array<std::byte, kPos + kJoints + kWeights + kTime + kKey> buf{};
    const std::array<float, 9> pos{0, 0, 0, 1, 0, 0, 0, 1, 0};
    const std::array<std::uint8_t, 12> joints{};
    const std::array<float, 12> weights{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    std::memcpy(buf.data(), pos.data(), kPos);
    std::memcpy(buf.data() + kPos, joints.data(), kJoints);
    std::memcpy(buf.data() + kPos + kJoints, weights.data(), kWeights);
    const float time = 0.0F;
    const std::array<float, 3> key{0.0F, 0.5F, 0.0F};
    std::memcpy(buf.data() + kPos + kJoints + kWeights, &time, kTime);
    std::memcpy(buf.data() + kPos + kJoints + kWeights + kTime, key.data(), kKey);
    return R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,1]}],)"
           R"("nodes":[{"name":"body","mesh":0,"skin":0,"translation":[0,0,3]},)"
           R"({"name":"Armature","scale":[2,2,2],"children":[2]},)"
           R"({"name":"bone_root","translation":[0,1,0],"children":[3]},)"
           R"({"name":"bone_tip","translation":[0,0.5,0]}],)"
           R"("skins":[{"joints":[2,3]}],)"
           R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"JOINTS_0":1,"WEIGHTS_0":2}}]}],)"
           R"("animations":[{"name":"hold","samplers":[{"input":3,"output":4}],)"
           R"("channels":[{"sampler":0,"target":{"node":3,"path":"translation"}}]}],)"
           R"("buffers":[{"byteLength":112,"uri":"data:application/octet-stream;base64,)" +
           base64(buf.data(), buf.size()) +
           R"("}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},)"
           R"({"buffer":0,"byteOffset":36,"byteLength":12},)"
           R"({"buffer":0,"byteOffset":48,"byteLength":48},)"
           R"({"buffer":0,"byteOffset":96,"byteLength":4},)"
           R"({"buffer":0,"byteOffset":100,"byteLength":12}],)"
           R"("accessors":[)"
           R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
           R"({"bufferView":1,"componentType":5121,"count":3,"type":"VEC4"},)"
           R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC4"},)"
           R"({"bufferView":3,"componentType":5126,"count":1,"type":"SCALAR","min":[0],"max":[0]},)"
           R"({"bufferView":4,"componentType":5126,"count":1,"type":"VEC3"}]})";
}

class GpuAnimationPose : public quat::test::WorldCommands {
protected:
    static void expect_vec3(const Json& v, glm::vec3 want) {
        ASSERT_TRUE(v.is_array() && v.size() == 3) << v.dump();
        EXPECT_NEAR(v[0].get<float>(), want.x, 1e-4F) << v.dump();
        EXPECT_NEAR(v[1].get<float>(), want.y, 1e-4F) << v.dump();
        EXPECT_NEAR(v[2].get<float>(), want.z, 1e-4F) << v.dump();
    }
};

TEST_F(GpuAnimationPose, SpawnedModelWithJointEntities) {
    QUAT_REQUIRE_GPU(g);
    register_commands();
    const auto dir = std::filesystem::temp_directory_path() / "quat_animation_pose_gltf";
    std::filesystem::create_directories(dir);
    const auto gltf = dir / "armature.gltf";
    std::ofstream(gltf) << armature_model();

    engine::asset::AssetManager assets;
    auto roots = s::GltfLoader::instantiate(gltf, g->allocator, g->transfer, assets, scene);
    ASSERT_OK(roots);
    ASSERT_EQ(roots->size(), 1U) << "two glTF roots share one model root";
    ASSERT_TRUE(reg().all_of<s::Animator>(roots->front()));
    s::animation_system(reg(), 1.0F / 60.0F);

    const Json r = ok("animation.pose", {{"entity", static_cast<std::uint32_t>(roots->front())}});
    ASSERT_EQ(r["skins"].size(), 1U) << r.dump();
    const Json& skin = r["skins"][0];
    EXPECT_EQ(skin["name"], "body");
    ASSERT_EQ(skin["posed"], true) << r.dump();
    ASSERT_EQ(skin["joints"].size(), 2U);
    expect_vec3(skin["joints"][0]["position"], {0.0F, 2.0F, 0.0F});
    expect_vec3(skin["joints"][1]["position"], {0.0F, 3.0F, 0.0F});
    expect_vec3(skin["joints"][1]["scale"], {2.0F, 2.0F, 2.0F});

    // World poses are the joint entities' own.
    for (const char* joint : {"bone_root", "bone_tip"}) {
        const Json pose = ok("animation.pose", {{"entity", "body"}, {"joints", {joint}}});
        entt::entity je = entt::null;
        for (auto [e, name] : reg().view<s::Name>().each()) {
            if (name.value == joint) je = e;
        }
        ASSERT_NE(je, entt::entity{entt::null}) << joint << " has no entity";
        const glm::vec3 at(reg().get<s::Transform>(je).world[3]);
        expect_vec3(pose["skins"][0]["joints"][0]["position"], at);
    }

    // Local: the root carries the armature's scale and is not shifted by the
    // mesh node's offset; the tip is relative to the root.
    const Json local = ok("animation.pose", {{"entity", "body"}, {"space", "local"}});
    const Json& lj = local["skins"][0]["joints"];
    expect_vec3(lj[0]["position"], {0.0F, 2.0F, 0.0F});
    expect_vec3(lj[0]["scale"], {2.0F, 2.0F, 2.0F});
    expect_vec3(lj[1]["position"], {0.0F, 0.5F, 0.0F});
    expect_vec3(lj[1]["scale"], {1.0F, 1.0F, 1.0F});

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

} // namespace
