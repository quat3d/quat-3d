// visibility_system: derive Hidden / Disabled from Visibility down the
// scene graph (components.hpp; ROADMAP E8.4b).

#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace engine::scene {

namespace {

// Tag `root` and everything below it. The walk follows `Children` (kept in
// step with `Parent` by Scene::set_parent) and skips an already tagged
// entity with its subtree, which also ends a (malformed) cyclic hierarchy.
void tag_subtree(entt::registry& registry, entt::entity root, bool disabled) {
    std::vector<entt::entity> stack{root};
    while (!stack.empty()) {
        const entt::entity e = stack.back();
        stack.pop_back();
        if (!registry.valid(e)) continue;
        const bool had_hidden = registry.all_of<Hidden>(e);
        const bool had_disabled = registry.all_of<Disabled>(e);
        if (had_hidden && (had_disabled || !disabled)) continue;
        registry.emplace_or_replace<Hidden>(e);
        if (disabled) registry.emplace_or_replace<Disabled>(e);
        if (const auto* children = registry.try_get<Children>(e)) {
            for (const entt::entity child : children->entities) stack.push_back(child);
        }
    }
}

} // namespace

void visibility_system(entt::registry& registry) {
    registry.clear<Hidden>();
    registry.clear<Disabled>();
    // Disabled subtrees first: they also set Hidden, and a hidden-only pass
    // over the same subtree then stops at the existing tags.
    for (const auto [e, v] : registry.view<const Visibility>().each()) {
        if (!v.enabled) tag_subtree(registry, e, true);
    }
    for (const auto [e, v] : registry.view<const Visibility>().each()) {
        if (!v.visible) tag_subtree(registry, e, false);
    }
}

bool is_visible(const entt::registry& registry, entt::entity e) {
    return registry.valid(e) && !registry.all_of<Hidden>(e);
}

bool is_enabled(const entt::registry& registry, entt::entity e) {
    return registry.valid(e) && !registry.all_of<Disabled>(e);
}

} // namespace engine::scene
