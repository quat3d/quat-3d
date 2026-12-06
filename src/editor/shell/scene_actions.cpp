#include "scene_actions.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include "../ui/icons.hpp"
#include "engine/scene/edit_history.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"

namespace engine::editor::shell {

namespace {

constexpr std::array k_kinds = {
    CreateKind{"empty", "Empty Entity", "", icon::box, "entity", "", "{}"},
    CreateKind{"cube", "Cube", "Shapes", icon::cuboid, "cube", "primitive", R"({"shape":"cube"})"},
    CreateKind{"sphere", "Sphere", "Shapes", icon::circle_dot, "sphere", "primitive",
               R"({"shape":"sphere"})"},
    CreateKind{"plane", "Plane", "Shapes", icon::layers, "plane", "primitive",
               R"({"shape":"plane"})"},
    CreateKind{"cylinder", "Cylinder", "Shapes", icon::cylinder, "cylinder",
               "primitive", R"({"shape":"cylinder"})"},
    CreateKind{"capsule", "Capsule", "Shapes", icon::pill, "capsule", "primitive",
               R"({"shape":"capsule"})"},
    CreateKind{"point_light", "Point Light", "Lights", icon::lightbulb, "point_light",
               "point_light", "{}"},
    CreateKind{"dir_light", "Directional Light", "Lights", icon::sun, "sun", "dir_light", "{}"},
    CreateKind{"camera", "Camera", "Other", icon::camera, "camera", "camera", "{}"},
    CreateKind{"audio_source", "Audio Source", "Other", icon::volume_2, "audio_source",
               "audio_source", "{}"},
    CreateKind{"terrain", "Terrain", "Other", icon::mountain, "terrain", "terrain", "{}"},
};

void collect_subtree(const entt::registry& r, entt::entity root, std::vector<entt::entity>& out) {
    out.push_back(root);
    if (const auto* children = r.try_get<scene::Children>(root)) {
        for (const entt::entity child : children->entities) collect_subtree(r, child, out);
    }
}

[[nodiscard]] bool all_finite(const glm::mat4& m) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            if (!std::isfinite(m[c][r])) return false;
        }
    }
    return true;
}

} // namespace

std::span<const CreateKind> create_kinds() { return k_kinds; }

entt::entity create_entity_of(scene::Scene& scene, const CreateKind& kind, entt::entity parent,
                              const glm::vec3& at, scene::EditHistory* undo) {
    entt::registry& r = scene.registry();
    scene::PendingSceneEdit pending;
    if (undo != nullptr) {
        // A new entity changes its parent's Children and nothing else.
        const std::array<entt::entity, 1> linked{parent};
        pending = undo->begin_scene_edit(scene, {}, linked);
    }
    const entt::entity e = scene.create_entity(std::string(kind.name));
    if (!kind.component.empty()) {
        const nlohmann::json params =
            nlohmann::json::parse(kind.params, nullptr, /*allow_exceptions=*/false);
        if (auto ok = scene::apply_component(r, e, kind.component, params, /*strict=*/false);
            !ok) {
            std::fprintf(stderr, "[editor] create %s failed: %s\n", std::string(kind.id).c_str(),
                         ok.error().message.c_str());
            r.destroy(e);
            if (undo != nullptr) undo->end_scene_edit(pending, {}, /*commit=*/false);
            return entt::null;
        }
    }
    glm::vec3 local = at;
    if (parent != entt::null && r.valid(parent) && scene.set_parent(e, parent)) {
        if (const auto* pt = r.try_get<scene::Transform>(parent)) {
            local = glm::vec3(glm::inverse(pt->world) * glm::vec4(at, 1.0F));
        }
    }
    auto& t = r.get<scene::Transform>(e);
    t.local = glm::translate(glm::mat4(1.0F), local) * t.local;
    if (undo != nullptr) undo->end_scene_edit(pending, "Create " + std::string(kind.label));
    return e;
}

namespace {

[[nodiscard]] std::string name_of(const entt::registry& r, entt::entity e) {
    if (const auto* n = r.try_get<scene::Name>(e); n != nullptr && !n->value.empty()) {
        return n->value;
    }
    return "entity " + std::to_string(static_cast<std::uint32_t>(e));
}

[[nodiscard]] entt::entity parent_of_entity(const entt::registry& r, entt::entity e) {
    const auto* p = r.valid(e) ? r.try_get<scene::Parent>(e) : nullptr;
    return p != nullptr ? p->entity : entt::entity{entt::null};
}

} // namespace

void delete_entity_tree(scene::Scene& scene, entt::entity root, entt::entity& selected,
                        scene::EditHistory* undo) {
    entt::registry& r = scene.registry();
    if (!r.valid(root)) return;
    std::vector<entt::entity> doomed;
    collect_subtree(r, root, doomed);
    scene::PendingSceneEdit pending;
    if (undo != nullptr) {
        // The subtree, and the parent whose Children list loses the root.
        const std::array<entt::entity, 1> linked{parent_of_entity(r, root)};
        pending = undo->begin_scene_edit(scene, doomed, linked);
    }
    const std::string label = "Delete " + name_of(r, root);
    // Unlink from the parent first so its Children list stays sane.
    scene.set_parent(root, entt::null);
    for (const entt::entity e : doomed) {
        if (e == selected) selected = entt::null;
        if (r.valid(e)) r.destroy(e);
    }
    if (undo != nullptr) undo->end_scene_edit(pending, label);
}

entt::entity duplicate_entity_of(scene::Scene& scene, entt::entity source, scene::EditHistory* undo) {
    if (!scene.registry().valid(source)) return entt::null;
    scene::PendingSceneEdit pending;
    if (undo != nullptr) {
        // The copy sits beside the source: its parent's Children gains it.
        const std::array<entt::entity, 1> linked{parent_of_entity(scene.registry(), source)};
        pending = undo->begin_scene_edit(scene, {}, linked);
    }
    const std::string label = "Duplicate " + name_of(scene.registry(), source);
    const entt::entity copy = scene::duplicate_entity(scene, source);
    if (undo != nullptr) undo->end_scene_edit(pending, label, copy != entt::null);
    return copy;
}

namespace {

// Applies `flag` (visible or enabled) to `e`'s Visibility as one undo step.
bool set_visibility_flag(scene::Scene& scene, entt::entity e, bool value, bool scene::Visibility::*flag,
                         const char* off_verb, const char* on_verb, scene::EditHistory* undo) {
    entt::registry& r = scene.registry();
    if (!r.valid(e)) return false;
    const auto* current = r.try_get<scene::Visibility>(e);
    if ((current != nullptr ? current->*flag : true) == value) return false;
    scene::PendingSceneEdit pending;
    if (undo != nullptr) {
        // Only this entity's Visibility changes.
        const std::array<entt::entity, 1> affected{e};
        pending = undo->begin_scene_edit(scene, affected);
    }
    const std::string label = std::string(value ? on_verb : off_verb) + " " + name_of(r, e);
    scene::Visibility& v = r.get_or_emplace<scene::Visibility>(e);
    v.*flag = value;
    if (v.visible && v.enabled) r.remove<scene::Visibility>(e);
    scene::mark_component_changed(r, e, "visibility");
    if (undo != nullptr) undo->end_scene_edit(pending, label);
    return true;
}

} // namespace

bool set_entity_visible(scene::Scene& scene, entt::entity e, bool visible, scene::EditHistory* undo) {
    return set_visibility_flag(scene, e, visible, &scene::Visibility::visible, "Hide", "Show", undo);
}

bool set_entity_enabled(scene::Scene& scene, entt::entity e, bool enabled, scene::EditHistory* undo) {
    return set_visibility_flag(scene, e, enabled, &scene::Visibility::enabled, "Disable", "Enable", undo);
}

glm::vec3 spawn_point(const glm::mat4& view, float distance) {
    const glm::mat4 cam = glm::inverse(view);
    const glm::vec3 pos(cam[3]);
    const glm::vec3 forward = -glm::normalize(glm::vec3(cam[2]));
    return pos + forward * distance;
}

glm::mat4 current_world(const entt::registry& registry, entt::entity e) {
    glm::mat4 world(1.0F);
    // Bounded walk: a corrupt chain (a cycle loaded from a file) cannot hang.
    for (std::size_t depth = 0; e != entt::null && registry.valid(e) && depth < 4096; ++depth) {
        if (const auto* t = registry.try_get<scene::Transform>(e)) world = t->local * world;
        const auto* up = registry.try_get<scene::Parent>(e);
        e = up != nullptr ? up->entity : entt::null;
    }
    return world;
}

namespace {

ReparentResult reparent_keep_world_impl(scene::Scene& scene, entt::entity child,
                                        entt::entity parent) {
    entt::registry& r = scene.registry();
    if (!r.valid(child) || (parent != entt::null && !r.valid(parent))) {
        return ReparentResult::refused;
    }
    const glm::mat4 world = current_world(r, child);
    const glm::mat4 parent_world = parent != entt::null ? current_world(r, parent) : glm::mat4(1.0F);
    // glm::inverse of a singular matrix divides by zero: a zero-scaled
    // parent (or a NaN / Inf anywhere in its chain, translation included)
    // has no local pose that keeps the child where it is. Checked before
    // anything changes.
    if (!all_finite(parent_world)) return ReparentResult::singular_parent;
    const float det = glm::determinant(glm::mat3(parent_world));
    if (!std::isfinite(det) || std::abs(det) < 1e-12F) return ReparentResult::singular_parent;
    if (!scene.set_parent(child, parent)) return ReparentResult::refused;
    if (auto* t = r.try_get<scene::Transform>(child)) {
        t->local = glm::inverse(parent_world) * world;
        t->world = world;
    }
    return ReparentResult::done;
}

} // namespace

ReparentResult reparent_keep_world(scene::Scene& scene, entt::entity child, entt::entity parent,
                                   scene::EditHistory* undo) {
    const entt::registry& r = scene.registry();
    if (undo == nullptr || !r.valid(child)) return reparent_keep_world_impl(scene, child, parent);
    // The child (its local transform and parent), and both parents' Children.
    const std::array<entt::entity, 1> affected{child};
    const std::array<entt::entity, 2> linked{parent_of_entity(r, child), parent};
    scene::PendingSceneEdit pending = undo->begin_scene_edit(scene, affected, linked);
    const std::string label = "Reparent " + name_of(r, child);
    const ReparentResult result = reparent_keep_world_impl(scene, child, parent);
    undo->end_scene_edit(pending, label, result == ReparentResult::done);
    return result;
}

} // namespace engine::editor::shell
