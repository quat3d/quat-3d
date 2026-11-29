// geometry.* / mesh.dynamic.* (ROADMAP R23.2) and the scene change log
// (A11.2): a store write changes what the entities showing that mesh draw
// without writing a component, so it reports them.

#include <cstdint>
#include <map>
#include <string>

#include <gtest/gtest.h>

#include "engine/core/event_ring.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/scene_changes.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

class GeometryCommands : public quat::test::WorldCommands {
protected:
    s::DynamicMeshStore store;
    engine::core::EventRing ring{256};

    void SetUp() override {
        services.dynamic_meshes = &store;
        register_commands();
    }
    entt::entity showing(const std::string& name, const std::string& mesh) {
        const entt::entity e = scene.create_entity(name);
        s::DynamicMesh d;
        d.mesh = mesh;
        reg().emplace<s::DynamicMesh>(e, std::move(d));
        return e;
    }
    // Entity -> components named by this frame's component_changed events.
    std::map<std::uint32_t, std::uint64_t> frame() {
        auto* log = s::change_log(reg());
        EXPECT_NE(log, nullptr);
        std::map<std::uint32_t, std::uint64_t> changed;
        if (log == nullptr) return changed;
        const std::uint64_t before = ring.last_seq();
        (void)log->flush(ring, 0.0);
        for (const auto& e : ring.query(before, 1000).events) {
            if (e.kind == engine::core::EventKind::component_changed) changed[e.entity_a] |= e.components;
        }
        return changed;
    }
    static std::uint32_t id(entt::entity e) { return static_cast<std::uint32_t>(entt::to_integral(e)); }
    static Json quad() {
        return {{"id", "quad"},
                {"positions", {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}},
                {"indices", {0, 2, 1, 0, 3, 2}}};
    }
};

TEST_F(GeometryCommands, StoreWritesReachTheSceneChangeLog) {
    const entt::entity a = showing("a", "quad");
    const entt::entity b = showing("b", "quad");
    const entt::entity other = showing("other", "rock");
    (void)frame(); // created this frame: entity_created, not component_changed
    const std::uint64_t bit = s::SceneChangeLog::component_bit("dynamic_mesh");
    ASSERT_NE(bit, 0U);

    (void)ok("mesh.dynamic.set", quad());
    auto changed = frame();
    EXPECT_EQ(changed[id(a)], bit);
    EXPECT_EQ(changed[id(b)], bit);
    EXPECT_EQ(changed.count(id(other)), 0U) << "it shows another mesh";

    // Refused writes report nothing.
    Json bad = quad();
    bad["indices"] = {0, 2, 9};
    (void)err("mesh.dynamic.set", bad, code::invalid_params);
    (void)err("mesh.dynamic.update_vertices", {{"id", "quad"}, {"first", 3}, {"positions", {{0, 0, 0}, {0, 0, 0}}}},
              code::invalid_params);
    (void)err("geometry.generate", {{"id", "quad"}, {"spec", {{"type", "nope"}}}}, code::invalid_params);
    EXPECT_TRUE(frame().empty());

    // Reads, and generating without an id (measuring only), report nothing.
    (void)ok("mesh.dynamic.get", {{"id", "quad"}});
    (void)ok("mesh.dynamic.list");
    (void)ok("geometry.generate", {{"spec", {{"type", "stone"}, {"seed", 3}}}});
    EXPECT_TRUE(frame().empty());

    (void)ok("mesh.dynamic.update_vertices", {{"id", "quad"}, {"first", 2}, {"positions", {{1, 0.5, 1}}}});
    changed = frame();
    EXPECT_EQ(changed[id(a)], bit);
    EXPECT_EQ(changed[id(b)], bit);

    (void)ok("geometry.generate", {{"id", "rock"}, {"spec", {{"type", "stone"}, {"seed", 3}}}});
    changed = frame();
    EXPECT_EQ(changed[id(other)], bit);
    EXPECT_EQ(changed.count(id(a)), 0U);

    (void)ok("mesh.dynamic.remove", {{"id", "quad"}});
    changed = frame();
    EXPECT_EQ(changed[id(a)], bit);
    EXPECT_EQ(changed[id(b)], bit);
    EXPECT_EQ(changed.count(id(other)), 0U);

    // Removing an id the store no longer holds changes nothing.
    EXPECT_EQ(ok("mesh.dynamic.remove", {{"id", "quad"}})["removed"], false);
    EXPECT_TRUE(frame().empty());
}

} // namespace
