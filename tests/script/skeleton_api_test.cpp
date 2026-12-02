// e:joint(name, space?) (A14.1, #333): a skeleton joint's pose from Lua, the
// same data as the animation.pose remote method.

#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "engine/animation/skeleton.hpp"
#include "engine/asset/asset_manager.hpp"
#include "engine/scene/animation_system.hpp"
#include "engine/scene/components.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

namespace anim = engine::animation;
namespace s = engine::scene;

// Root (1 up) -> Tip (0.5 further up).
[[nodiscard]] anim::SkeletonAsset two_bones() {
    anim::SkeletonAsset skel;
    anim::Joint root;
    root.name = "Root";
    root.translation = {0.0F, 1.0F, 0.0F};
    anim::Joint tip;
    tip.name = "Tip";
    tip.parent = 0;
    tip.node = 1;
    tip.translation = {0.0F, 0.5F, 0.0F};
    skel.joints = {root, tip};
    const std::vector<glm::mat4> bind = anim::compute_bind_world(skel);
    for (std::size_t i = 0; i < skel.joints.size(); ++i) skel.joints[i].inverse_bind = glm::inverse(bind[i]);
    return skel;
}

TEST_F(ScriptTest, JointPoseFromLua) {
    write("probe.lua", R"(
        function on_start(self)
            local m = scene.find("model")
            local w = m:joint("Tip")
            print("world", string.format("%.2f %.2f %.2f", w.position.x, w.position.y, w.position.z))
            local l = m:joint("Tip", "local")
            print("local", string.format("%.2f %.2f %.2f", l.position.x, l.position.y, l.position.z))
            print("scale", string.format("%.2f", w.scale.x))
            print("unposed", scene.find("fresh"):joint("Tip"))
            local ok, err = pcall(m.joint, m, "Tail")
            print("unknown", ok, err)
            ok, err = pcall(m.joint, m, "Tip", "bone")
            print("space", ok, err)
            ok, err = pcall(self.entity.joint, self.entity, "Tip")
            print("plain", ok, err)
        end
    )");
    engine::asset::AssetManager assets;
    const auto add_model = [&](const char* name) {
        const entt::entity model = scene.create_entity(name);
        scene.registry().get<s::Transform>(model).local =
            glm::translate(glm::mat4(1.0F), glm::vec3(3.0F, 0.0F, 0.0F));
        const entt::entity mesh = scene.create_entity(std::string(name) + "_mesh");
        EXPECT_TRUE(scene.set_parent(mesh, model));
        scene.registry().emplace<s::SkinnedMesh>(
            mesh, assets.load<anim::SkeletonAsset>("two_bones", [](const auto&) { return two_bones(); }),
            std::vector<glm::mat4>{});
        scene.registry().emplace<s::Animator>(mesh);
        return mesh;
    };
    (void)add_model("model");
    s::animation_system(scene.registry(), 1.0F / 60.0F);
    (void)add_model("fresh"); // added after the tick: not posed yet
    (void)scripted("probe", "probe.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "world\t3.00 1.50 0.00")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "local\t0.00 0.50 0.00"));
    EXPECT_TRUE(has_line(log, "scale\t1.00"));
    EXPECT_TRUE(has_line(log, "unposed\tnil"));
    EXPECT_TRUE(has_line(log, "unknown\tfalse\t"));
    EXPECT_TRUE(has_line(log, "no joint named 'Tail'"));
    EXPECT_TRUE(has_line(log, "space must be 'world' or 'local'"));
    EXPECT_TRUE(has_line(log, "no skinned mesh"));
}

} // namespace
} // namespace quat::test
