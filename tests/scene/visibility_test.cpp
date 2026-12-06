// visibility_system: Hidden / Disabled follow Visibility down the hierarchy.

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "app/frame_views.hpp"
#include "app/grass_runtime.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/scene/ocean.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "support/expect_ok.hpp"

namespace {

namespace s = engine::scene;
using json = nlohmann::json;

// root -> mid -> leaf, and a sibling under root.
struct Tree {
    entt::registry r;
    entt::entity root = r.create();
    entt::entity mid = r.create();
    entt::entity leaf = r.create();
    entt::entity sibling = r.create();

    Tree() {
        link(root, mid);
        link(mid, leaf);
        link(root, sibling);
    }
    void link(entt::entity parent, entt::entity child) {
        r.emplace<s::Parent>(child, parent);
        r.get_or_emplace<s::Children>(parent).entities.push_back(child);
    }
};

TEST(Visibility, NothingIsTaggedWithoutTheComponent) {
    Tree t;
    s::visibility_system(t.r);
    EXPECT_TRUE(t.r.view<s::Hidden>().empty());
    EXPECT_TRUE(t.r.view<s::Disabled>().empty());
    EXPECT_TRUE(s::is_visible(t.r, t.leaf));
    EXPECT_TRUE(s::is_enabled(t.r, t.leaf));
}

TEST(Visibility, HidingAnEntityHidesItsDescendantsOnly) {
    Tree t;
    t.r.emplace<s::Visibility>(t.mid, s::Visibility{.visible = false});
    s::visibility_system(t.r);
    EXPECT_FALSE(s::is_visible(t.r, t.mid));
    EXPECT_FALSE(s::is_visible(t.r, t.leaf));
    EXPECT_TRUE(s::is_visible(t.r, t.root));
    EXPECT_TRUE(s::is_visible(t.r, t.sibling));
    EXPECT_TRUE(s::is_enabled(t.r, t.leaf)); // hidden is not disabled
}

TEST(Visibility, DisablingHidesAndDisablesTheSubtree) {
    Tree t;
    t.r.emplace<s::Visibility>(t.root, s::Visibility{.enabled = false});
    s::visibility_system(t.r);
    for (const entt::entity e : {t.root, t.mid, t.leaf, t.sibling}) {
        EXPECT_FALSE(s::is_visible(t.r, e));
        EXPECT_FALSE(s::is_enabled(t.r, e));
    }
}

TEST(Visibility, ADisabledAndAHiddenAncestorCombine) {
    Tree t;
    t.r.emplace<s::Visibility>(t.mid, s::Visibility{.visible = false});
    t.r.emplace<s::Visibility>(t.leaf, s::Visibility{.enabled = false});
    s::visibility_system(t.r);
    EXPECT_FALSE(s::is_enabled(t.r, t.leaf));
    EXPECT_TRUE(s::is_enabled(t.r, t.mid));
    EXPECT_FALSE(s::is_visible(t.r, t.leaf));
}

TEST(Visibility, TagsAreRebuiltEachRun) {
    Tree t;
    t.r.emplace<s::Visibility>(t.mid, s::Visibility{.visible = false});
    s::visibility_system(t.r);
    ASSERT_FALSE(s::is_visible(t.r, t.leaf));
    t.r.get<s::Visibility>(t.mid).visible = true;
    s::visibility_system(t.r);
    EXPECT_TRUE(s::is_visible(t.r, t.leaf));
    t.r.remove<s::Visibility>(t.mid);
    s::visibility_system(t.r);
    EXPECT_TRUE(s::is_visible(t.r, t.mid));
}

TEST(Visibility, ACyclicHierarchyTerminates) {
    Tree t;
    t.link(t.leaf, t.root); // malformed: root below its own descendant
    t.r.emplace<s::Visibility>(t.mid, s::Visibility{.visible = false});
    s::visibility_system(t.r);
    EXPECT_FALSE(s::is_visible(t.r, t.root));
    EXPECT_FALSE(s::is_visible(t.r, t.mid));
    EXPECT_FALSE(s::is_visible(t.r, t.leaf));
}

// Through Scene: re-parenting moves the inherited state with the entity.
TEST(Visibility, ReparentingChangesWhatAChildInherits) {
    s::Scene scene;
    const entt::entity hidden = scene.create_entity("Hidden");
    const entt::entity shown = scene.create_entity("Shown");
    const entt::entity child = scene.create_entity("Child");
    scene.registry().emplace<s::Visibility>(hidden, s::Visibility{.visible = false});
    ASSERT_TRUE(scene.set_parent(child, hidden));
    scene.tick(0.016F);
    EXPECT_FALSE(s::is_visible(scene.registry(), child));
    ASSERT_TRUE(scene.set_parent(child, shown));
    scene.tick(0.016F);
    EXPECT_TRUE(s::is_visible(scene.registry(), child)) << "moved out of the hidden parent";
    ASSERT_TRUE(scene.set_parent(child, hidden));
    scene.tick(0.016F);
    EXPECT_FALSE(s::is_visible(scene.registry(), child)) << "moved back under it";
    ASSERT_TRUE(scene.set_parent(child, entt::null));
    scene.tick(0.016F);
    EXPECT_TRUE(s::is_visible(scene.registry(), child)) << "detached to a root";
}

// Destroying a hidden parent leaves a child with a dangling Parent: it is
// not hidden by a parent that no longer exists, and nothing crashes.
TEST(Visibility, ADestroyedHiddenParentHidesNothing) {
    s::Scene scene;
    const entt::entity parent = scene.create_entity("Parent");
    const entt::entity child = scene.create_entity("Child");
    scene.registry().emplace<s::Visibility>(parent, s::Visibility{.visible = false});
    ASSERT_TRUE(scene.set_parent(child, parent));
    scene.tick(0.016F);
    ASSERT_FALSE(s::is_visible(scene.registry(), child));
    scene.registry().destroy(parent);
    scene.tick(0.016F);
    EXPECT_TRUE(s::is_visible(scene.registry(), child));
    EXPECT_FALSE(s::is_visible(scene.registry(), parent)) << "an invalid entity is not visible";
}

// The tags exist by the time Scene::tick reaches pre_render, and are
// recomputed each tick.
TEST(Visibility, SceneTickDerivesTheTagsBeforePreRender) {
    s::Scene scene;
    const entt::entity e = scene.create_entity("E");
    scene.registry().emplace<s::Visibility>(e, s::Visibility{.enabled = false});
    bool seen_hidden = false;
    bool seen_disabled = false;
    s::SceneTickHooks hooks;
    hooks.pre_render = [&](float) {
        seen_hidden = scene.registry().all_of<s::Hidden>(e);
        seen_disabled = scene.registry().all_of<s::Disabled>(e);
    };
    scene.tick(0.016F, {}, hooks);
    EXPECT_TRUE(seen_hidden);
    EXPECT_TRUE(seen_disabled);
}

// E8.4b2: the scene's draw list leaves out hidden entities, own or inherited.
TEST(Visibility, TheSceneDrawListSkipsHiddenEntities) {
    s::Scene scene;
    const entt::entity parent = scene.create_entity("Parent");
    const entt::entity child = scene.create_entity("Child");
    const entt::entity other = scene.create_entity("Other");
    ASSERT_TRUE(scene.set_parent(child, parent));
    for (const entt::entity e : {parent, child, other}) scene.registry().emplace<s::MeshRenderer>(e);
    scene.tick(0.016F);
    EXPECT_EQ(scene.draw_list().size(), 3U);
    scene.registry().emplace<s::Visibility>(parent, s::Visibility{.visible = false});
    scene.tick(0.016F);
    EXPECT_EQ(scene.draw_list().size(), 1U) << "the parent and its child are not drawn";
    scene.registry().get<s::Visibility>(parent).visible = true;
    scene.tick(0.016F);
    EXPECT_EQ(scene.draw_list().size(), 3U);
}

// The views FrameRenderer::gather draws and lights with leave out Hidden
// entities: meshes (colour, shadows, skinning, picking derive from them) and
// point lights.
TEST(Visibility, TheGatherViewsSkipHiddenEntities) {
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity group = scene.create_entity("Group");
    const entt::entity lamp = scene.create_entity("Lamp");
    const entt::entity crate = scene.create_entity("Crate");
    const entt::entity free_lamp = scene.create_entity("FreeLamp");
    ASSERT_TRUE(scene.set_parent(lamp, group));
    r.emplace<s::PointLight>(lamp);
    r.emplace<s::PointLight>(free_lamp);
    r.emplace<s::MeshRenderer>(crate);
    r.emplace<s::MeshRenderer>(lamp);
    const auto count = [&] {
        std::size_t meshes = 0;
        std::size_t lights = 0;
        for (auto it : s::drawable_mesh_view(r).each()) { (void)it; ++meshes; }
        for (auto it : s::lighting_point_light_view(r).each()) { (void)it; ++lights; }
        return std::pair{meshes, lights};
    };
    scene.tick(0.016F);
    EXPECT_EQ(count(), (std::pair<std::size_t, std::size_t>{2U, 2U}));
    r.emplace<s::Visibility>(group, s::Visibility{.visible = false});
    r.emplace<s::Visibility>(crate, s::Visibility{.enabled = false});
    scene.tick(0.016F);
    EXPECT_EQ(count(), (std::pair<std::size_t, std::size_t>{0U, 1U}))
        << "the hidden group's lamp and the disabled crate are gone; the free lamp stays";
}

// E8.4b3: the render-side systems that do not read the draw lists skip Hidden
// entities too: particle emitters, fog volumes, the grass field, the ocean.
TEST(Visibility, TheOtherRenderSystemsSkipHiddenEntities) {
    // (a view's size_hint is its pool size, not the filtered count)
    const auto count = [](const auto& view) {
        std::size_t n = 0;
        for (const entt::entity e : view) { (void)e; ++n; }
        return n;
    };
    s::Scene scene;
    entt::registry& r = scene.registry();
    const entt::entity group = scene.create_entity("Group");
    const entt::entity fx = scene.create_entity("Fx");
    ASSERT_TRUE(scene.set_parent(fx, group));
    r.emplace<s::ParticleEmitter>(fx);
    r.emplace<s::FogVolume>(fx);
    const entt::entity meadow = scene.create_entity("Meadow");
    r.emplace<s::Grass>(meadow);
    const entt::entity sea = scene.create_entity("Sea");
    r.emplace<s::Ocean>(sea);
    scene.tick(0.016F);
    EXPECT_EQ(count(s::visible_particle_emitters(r)), 1U);
    EXPECT_EQ(count(quat::app::visible_fog_volumes(r)), 1U);
    EXPECT_TRUE(quat::app::active_grass(r).has_value());
    EXPECT_TRUE(s::frame_ocean(r).has_value());

    r.emplace<s::Visibility>(group, s::Visibility{.visible = false});
    r.emplace<s::Visibility>(meadow, s::Visibility{.visible = false});
    r.emplace<s::Visibility>(sea, s::Visibility{.visible = false});
    scene.tick(0.016F);
    EXPECT_EQ(count(s::visible_particle_emitters(r)), 0U) << "hidden through the parent";
    EXPECT_EQ(count(quat::app::visible_fog_volumes(r)), 0U);
    EXPECT_FALSE(quat::app::active_grass(r).has_value());
    EXPECT_FALSE(s::frame_ocean(r).has_value());
    EXPECT_TRUE(s::find_ocean(r) != entt::null) << "buoyancy still finds the sea";
}

// A scene file round trip: encode, re-apply strictly to a fresh entity.
TEST(Visibility, TheCodecRoundTrips) {
    entt::registry r;
    const entt::entity a = r.create();
    ASSERT_OK(s::apply_component(r, a, "visibility", json{{"visible", false}, {"enabled", true}}, true));
    const json encoded = s::encode_components(r, a, {});
    ASSERT_TRUE(encoded.contains("visibility"));
    const entt::entity b = r.create();
    for (const auto& [name, value] : encoded.items()) {
        ASSERT_OK(s::apply_component(r, b, name, value, true)) << name;
    }
    EXPECT_EQ(s::encode_components(r, b, {}), encoded);
    EXPECT_FALSE(r.get<s::Visibility>(b).visible);
    EXPECT_TRUE(r.get<s::Visibility>(b).enabled);
}

TEST(Visibility, StrictModeRefusesWrongTypes) {
    entt::registry r;
    const entt::entity e = r.create();
    EXPECT_FALSE(s::apply_component(r, e, "visibility", json{{"enabled", "no"}}, true).has_value());
    EXPECT_FALSE(s::apply_component(r, e, "visibility", json{{"enabled", 0}}, true).has_value());
    EXPECT_FALSE(s::apply_component(r, e, "visibility", json::array({true}), true).has_value());
    EXPECT_FALSE(s::apply_component(r, e, "visibility", json("hidden"), true).has_value());
}

TEST(Visibility, TheCodecReadsAndWritesBothFlags) {
    entt::registry r;
    const entt::entity e = r.create();
    ASSERT_OK(s::apply_component(r, e, "visibility", json{{"visible", false}}, true));
    EXPECT_FALSE(r.get<s::Visibility>(e).visible);
    EXPECT_TRUE(r.get<s::Visibility>(e).enabled);
    ASSERT_OK(s::apply_component(r, e, "visibility", json{{"enabled", false}}, true));
    EXPECT_EQ(s::encode_components(r, e, {}).at("visibility"),
              (json{{"visible", false}, {"enabled", false}}));
    EXPECT_FALSE(s::apply_component(r, e, "visibility", json{{"visble", true}}, true).has_value())
        << "a misspelt field is refused in strict mode";
    EXPECT_FALSE(s::apply_component(r, e, "visibility", json{{"visible", 1}}, true).has_value());
}

} // namespace
