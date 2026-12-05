// visibility_system: Hidden / Disabled follow Visibility down the hierarchy.

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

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
