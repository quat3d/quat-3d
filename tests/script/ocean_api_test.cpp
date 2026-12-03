// R16.1: the Lua `ocean.get` / `ocean.set` / `ocean.height` bindings (the
// same surface as the remote ocean.* commands); R16.2: `ocean.buoyancy`.

#include "engine/scene/ocean.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using namespace engine::scene;

TEST_F(ScriptTest, OceanFromLua) {
    write("ocean.lua", R"(
        function on_start(self)
            print("before", ocean.get().in_scene)
            local o = ocean.set({ wind_from_weather = false, wind_speed = 8, amplitude = 0,
                                  sea_level = 1.5, resolution = 64, cascade_m = { 200, 40, 8 } })
            print("set", o.in_scene, o.effective_wind_speed, o.sea_level)
            print("height", string.format("%.2f", ocean.height(12, -3)))
            local u = ocean.velocity(12, -3)
            print("velocity", u.x, u.y, u.z)
            local ok, err = pcall(ocean.set, { resolution = 100 })
            print("bad", ok, err)
        end
    )");
    (void)scripted("sea", "ocean.lua");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "before\tfalse")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "set\ttrue\t8.0\t1.5"));
    EXPECT_TRUE(has_line(log, "height\t1.50"));
    EXPECT_TRUE(has_line(log, "velocity\t0.0\t0.0\t0.0")) << ::testing::PrintToString(log); // calm water
    EXPECT_TRUE(has_line(log, "bad\tfalse\tocean.set: "));
    EXPECT_TRUE(has_line(log, "resolution"));
    const entt::entity e = find_ocean(scene.registry());
    ASSERT_NE(e, entt::entity{entt::null});
    EXPECT_EQ(scene.registry().get<Ocean>(e).resolution, 64U);
}

TEST_F(ScriptTest, OceanBuoyancyFromLua) {
    write("float.lua", R"(
        function on_start(self)
            ocean.set({ amplitude = 0, resolution = 64, cascade_m = { 200, 40, 8 } })
            local b = ocean.buoyancy(self.entity)
            print("before", b.simulated)
            local ok, err = pcall(ocean.buoyancy, scene.find("plain"))
            print("plain", ok, err)
        end
    )");
    const entt::entity crate = scripted("crate", "float.lua");
    auto& r = scene.registry();
    r.emplace<Buoyancy>(crate);
    (void)scene.create_entity("plain");
    start();
    frames();
    const auto log = script_log();
    EXPECT_TRUE(has_line(log, "before\tfalse")) << ::testing::PrintToString(log);
    EXPECT_TRUE(has_line(log, "plain\tfalse\tocean.buoyancy: the entity has no buoyancy component"));
}

} // namespace
} // namespace quat::test
