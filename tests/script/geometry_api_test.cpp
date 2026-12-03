// R23.2: the Lua `geometry` table writes the dynamic mesh store. Scripts run
// in Play, so these writes are gameplay and, like set_position, are not
// reported to the scene change log (A11.2); the remote methods' are
// (GeometryCommands.StoreWritesReachTheSceneChangeLog).

#include <cstdint>

#include "engine/core/event_ring.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/scene_changes.hpp"
#include "script/script_fixture.hpp"

namespace quat::test {
namespace {

using namespace engine::scene;

TEST_F(ScriptTest, GeometryWritesAreGameplayAndNotReported) {
    DynamicMeshStore store;
    const entt::entity shown = scene.create_entity("shown");
    DynamicMesh d;
    d.mesh = "quad";
    scene.registry().emplace<DynamicMesh>(shown, std::move(d));
    write("geo.lua", R"(
        function on_start(self)
            geometry.set_mesh({ id = "quad",
                                positions = { {0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1} },
                                indices = { 0, 2, 1, 0, 3, 2 } })
            local ok = pcall(geometry.set_mesh, { id = "quad", positions = { {0, 0, 0} }, indices = { 0, 0, 7 } })
            print("bad", ok)
        end
    )");
    (void)scripted("geo", "geo.lua");
    engine::script::ScriptServices services;
    services.dynamic_meshes = &store;
    runtime.emplace(engine::script::ScriptRuntime::Options{engine::core::ConfinedRoot{dir.path(), {}}, {}, false});
    runtime->set_services(services);

    auto* log = change_log(scene.registry());
    ASSERT_NE(log, nullptr);
    engine::core::EventRing ring(256);
    (void)log->flush(ring, 0.0); // entity creation
    ASSERT_OK(runtime->start(scene));
    frames();
    EXPECT_TRUE(has_line(script_log(), "bad\tfalse"));
    EXPECT_NE(store.mesh("quad"), nullptr);

    const std::uint64_t before = ring.last_seq();
    (void)log->flush(ring, 0.0);
    std::uint64_t components = 0;
    for (const auto& e : ring.query(before, 1000).events) {
        if (e.kind == engine::core::EventKind::component_changed &&
            e.entity_a == static_cast<std::uint32_t>(entt::to_integral(shown))) {
            components |= e.components;
        }
    }
    EXPECT_EQ(components & SceneChangeLog::component_bit("dynamic_mesh"), 0U);
}

} // namespace
} // namespace quat::test
