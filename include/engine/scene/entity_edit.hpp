#pragma once

// Undoable scene edits (ROADMAP E1): the core::Command implementations the
// editor and the remote endpoint record on a core::CommandStack.
//
//   * An EntityEditCommand is a property edit: one entity's name and codec
//     components before and after (an inspector field, a gizmo drag, a
//     rename, adding or removing a component). It holds only that entity's
//     values, merges with the next edit of the same `merge_target` (one drag
//     is one undo step), and reverts and re-applies through the component
//     codecs, so it is as cheap as the entity is small.
//   * A SceneRestoreCommand is a structural edit (create, delete, duplicate,
//     re-parent): the whole scene before and after, as exact SceneSnapshots.
//     Entity identifiers come back unchanged, so selections and later
//     commands that name an entity stay valid. It costs the scene's size per
//     entry (bytes() says so, and the stack's budget evicts accordingly).
//
// Both commands refer to the Scene they were made for, which must outlive
// the stack (or the stack must be cleared first: loading another scene).

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <entt/entity/entity.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/command_stack.hpp"
#include "engine/core/error.hpp"
#include "engine/scene/scene_snapshot.hpp"

namespace engine::scene {

class Scene;

// What a property edit can change on one entity: its Name and its writable
// codec components as JSON (the scene-file form: the transform as a matrix).
struct EntityValues {
    bool           exists = false;
    std::string    name;
    nlohmann::json components = nlohmann::json::object();

    friend bool operator==(const EntityValues&, const EntityValues&) = default;
};

// `entity`'s values (exists is false for an invalid entity).
[[nodiscard]] EntityValues capture_entity_values(const Scene& scene, entt::entity entity);

// Makes `entity` carry exactly `values`: its name, each component in
// `values` applied through its codec, and every removable writable component
// not in `values` removed. A component that already encodes to the same JSON
// is left alone (applying it again could restart what it drives). With a
// non-empty `only`, just those components are touched. Components apply in
// the registry's canonical order, so one that refers to another comes after
// it. `components` false restores the name alone and leaves every component
// as it is (a rename). Fails when the entity is invalid or `values.exists` is
// false.
[[nodiscard]] std::expected<void, core::Error>
restore_entity_values(Scene& scene, entt::entity entity, const EntityValues& values,
                      std::span<const std::string> only = {}, bool components = true);

// A property edit of `entity`, from `before` to `after`. A non-zero
// `merge_target` merges consecutive edits of one entity with the same target
// (hash the widget or gizmo, never the values); 0 never merges. Record it
// with CommandStack::record when the edit already happened (the editor's
// widgets write the value themselves), or execute() it to apply `after`.
[[nodiscard]] std::unique_ptr<core::Command>
make_entity_edit(Scene& scene, entt::entity entity, std::string label, EntityValues before,
                 EntityValues after, std::uint64_t merge_target = 0);

// A structural edit: the scene as it was before and after. Reverting and
// re-applying restore the matching snapshot (exact mode). Record it with
// CommandStack::record after the edit was made.
[[nodiscard]] std::unique_ptr<core::Command>
make_scene_edit(Scene& scene, std::string label, SceneSnapshot before, SceneSnapshot after);

// A structural edit that touched a few entities (`touched`: everything either
// snapshot can hold, created entities included): those before and after.
// Reverting and re-applying put exactly them back (restore_entities), leaving
// the rest of the scene, and anything edited there since, alone.
[[nodiscard]] std::unique_ptr<core::Command>
make_subtree_edit(Scene& scene, std::string label, EntitySnapshot before, EntitySnapshot after,
                  std::vector<entt::entity> touched);

} // namespace engine::scene
