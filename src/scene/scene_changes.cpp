// Scene change log — see include/engine/scene/scene_changes.hpp.

#include "engine/scene/scene_changes.hpp"

#include <algorithm>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"

namespace engine::scene {

namespace {

[[nodiscard]] std::uint32_t id_of(entt::entity e) {
    return static_cast<std::uint32_t>(entt::to_integral(e));
}

void on_transform_constructed(entt::registry& registry, entt::entity entity) {
    if (auto* log = change_log(registry)) log->entity_created(entity);
}

void on_transform_destroyed(entt::registry& registry, entt::entity entity) {
    if (auto* log = change_log(registry)) log->entity_destroyed(entity);
}

// Renames through replace / emplace_or_replace (remote scene.update, scene
// files). Name is not a codec component, so the event names none.
void on_name_updated(entt::registry& registry, entt::entity entity) {
    if (auto* log = change_log(registry)) log->component_changed(entity, {});
}

} // namespace

SceneChangeLog::EntityChange& SceneChangeLog::touch(entt::entity entity) {
    const std::uint32_t id = id_of(entity);
    auto [it, inserted] = entities_.try_emplace(id);
    if (inserted) order_.push_back(id);
    return it->second;
}

void SceneChangeLog::entity_created(entt::entity entity) {
    ++changes_;
    EntityChange& c = touch(entity);
    c.created = true;
    c.destroyed = false; // an id recycled within the frame is a new entity
}

void SceneChangeLog::entity_destroyed(entt::entity entity) {
    ++changes_;
    touch(entity).destroyed = true;
}

void SceneChangeLog::component_changed(entt::entity entity, std::string_view component) {
    ++changes_;
    EntityChange& c = touch(entity);
    c.changed = true;
    c.components |= component_bit(component);
}

void SceneChangeLog::scene_loaded() {
    loaded_ = true;
    ++loads_;
    ++changes_;
}

void SceneChangeLog::selection_changed(entt::entity selected) {
    selection_dirty_ = true;
    selection_ = selected == entt::null ? core::Event::no_entity : id_of(selected);
}

void SceneChangeLog::file_changed(core::EventKind kind) {
    if (kind == core::EventKind::script_changed) scripts_ = true;
    if (kind == core::EventKind::shader_changed) shaders_ = true;
}

void SceneChangeLog::note(core::EventKind kind, std::uint32_t entity, std::uint64_t value) {
    if (notes_.size() >= notes_per_frame) {
        ++dropped_notes_;
        return;
    }
    notes_.push_back(Note{kind, entity, value});
}

bool SceneChangeLog::empty() const {
    return entities_.empty() && !loaded_ && !selection_dirty_ && !scripts_ && !shaders_ && notes_.empty() &&
           dropped_notes_ == 0;
}

std::uint64_t SceneChangeLog::component_bit(std::string_view name) {
    if (name.empty()) return 0;
    const auto infos = component_infos();
    for (std::size_t i = 0; i < infos.size(); ++i) {
        if (infos[i].name == name) {
            return std::uint64_t{1} << std::min<std::size_t>(i, other_component_bit);
        }
    }
    return 0;
}

std::size_t SceneChangeLog::flush(core::EventRing& ring, double time_s,
                                  std::size_t entity_budget) {
    std::size_t pushed = 0;
    const auto push = [&](core::EventKind kind, std::uint32_t entity, std::uint64_t components) {
        core::Event e;
        e.kind = kind;
        e.time_s = time_s;
        e.entity_a = entity;
        e.components = components;
        ring.push(e);
        ++pushed;
    };

    // Entities that changed in a way a reader can see: an entity created and
    // destroyed within the frame never existed for it.
    std::vector<std::pair<std::uint32_t, EntityChange>> changes;
    changes.reserve(order_.size());
    for (const std::uint32_t id : order_) {
        const EntityChange& c = entities_.at(id);
        if (c.created && c.destroyed) continue;
        changes.emplace_back(id, c);
    }
    std::sort(changes.begin(), changes.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    if (loaded_) {
        push(core::EventKind::scene_loaded, core::Event::no_entity, 0);
    } else if (changes.size() > entity_budget) {
        push(core::EventKind::scene_changed, core::Event::no_entity, changes.size());
    } else {
        for (const auto& [id, c] : changes) {
            if (c.destroyed) {
                push(core::EventKind::entity_destroyed, id, 0);
            } else if (c.created) {
                push(core::EventKind::entity_created, id, 0);
            } else if (c.changed) {
                push(core::EventKind::component_changed, id, c.components);
            }
        }
    }
    if (selection_dirty_) push(core::EventKind::selection_changed, selection_, 0);
    if (scripts_) push(core::EventKind::script_changed, core::Event::no_entity, 0);
    if (shaders_) push(core::EventKind::shader_changed, core::Event::no_entity, 0);
    for (const Note& n : notes_) push(n.kind, n.entity, n.value);
    if (dropped_notes_ > 0) ring.drop(dropped_notes_);

    entities_.clear();
    order_.clear();
    notes_.clear();
    dropped_notes_ = 0;
    loaded_ = selection_dirty_ = scripts_ = shaders_ = false;
    return pushed;
}

void attach_change_log(entt::registry& registry) {
    if (registry.ctx().contains<SceneChangeLog>()) return;
    registry.ctx().emplace<SceneChangeLog>();
    registry.on_construct<Transform>().connect<&on_transform_constructed>();
    registry.on_destroy<Transform>().connect<&on_transform_destroyed>();
    registry.on_update<Name>().connect<&on_name_updated>();
}

SceneChangeLog* change_log(entt::registry& registry) {
    return registry.ctx().find<SceneChangeLog>();
}

void mark_component_changed(entt::registry& registry, entt::entity entity,
                            std::string_view component) {
    if (auto* log = change_log(registry)) log->component_changed(entity, component);
}

} // namespace engine::scene
