#pragma once

// EditorUndo — the editor's undo history (ROADMAP E1.2). It owns the
// core::CommandStack and turns what the editor does into commands:
//
//   * property edits: the frame scope captures the selected entity's values
//     before the panels draw and after, and records one EntityEdit when they
//     differ (inspector fields, the gizmo, add / remove component, any panel
//     that writes the selected entity). The merge target is the active widget
//     (or the gizmo), so one drag is one undo step.
//   * structural edits (create, delete, duplicate, re-parent): the operation
//     runs between begin_scene_edit and end_scene_edit, which keep the scene
//     before and after as exact snapshots.
//
// Nothing is recorded while the scene plays (the edits are discarded at
// Stop). A scene load or swap the editor did not make itself (a remote
// scene.load) clears the history, since the entities it names are gone.
// Private editor header; no ImGui here, so the logic runs in plain tests.

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include <entt/entity/entity.hpp>

#include "engine/core/command_stack.hpp"
#include "engine/core/error.hpp"
#include "engine/scene/entity_edit.hpp"
#include "engine/scene/scene_snapshot.hpp"

namespace engine::scene {
class Scene;
}

namespace engine::editor::shell {

// The selected entity's values at the start of a frame, kept until the frame
// ends (inactive when nothing is being recorded).
struct PendingPropertyEdit {
    scene::Scene*       scene = nullptr;
    entt::entity        entity = entt::null;
    scene::EntityValues before;
    bool                active = false;
};

// The whole scene before a structural edit.
struct PendingSceneEdit {
    scene::Scene*        scene = nullptr;
    scene::SceneSnapshot before;
    bool                 active = false;
};

class EditorUndo {
public:
    core::CommandStack stack;

    // Per frame, before anything draws. `recording` is false while the scene
    // plays. Detects a scene load or swap the editor did not make (the
    // history is cleared) and re-syncs after one it did (Play / Stop).
    void begin_frame(scene::Scene* scene, bool recording, bool scene_swap_expected);

    // Property edits (see the file comment). `armed` says an edit can happen
    // this frame (input is active): a quiet frame captures nothing.
    [[nodiscard]] PendingPropertyEdit begin_property_edit(scene::Scene& scene, entt::entity entity,
                                                          bool armed);
    // Records the edit when the values changed and no structural edit ran
    // this frame. `merge_target` is the active widget's id (0: never merge).
    void end_property_edit(PendingPropertyEdit& pending, std::uint64_t merge_target);

    // A structural edit: capture before, run the operation, then end with
    // `commit` true when it changed the scene (false: nothing to record).
    [[nodiscard]] PendingSceneEdit begin_scene_edit(scene::Scene& scene);
    void end_scene_edit(PendingSceneEdit& pending, std::string label, bool commit = true);

    // A rename of one entity from the hierarchy (not necessarily selected).
    void record_rename(scene::Scene& scene, entt::entity entity, std::string_view before,
                       std::string_view after);

    // The next property edit starts a new undo step.
    void seal() { stack.seal(); }

    // The document was saved / replaced.
    void mark_saved() { stack.mark_clean(); }
    void reset();

    // Undo / redo one step. They re-sync the scene-load counter, since
    // restoring a snapshot counts as a load the editor itself made. A failure
    // (an entity that is gone) is returned and leaves the history unchanged.
    [[nodiscard]] std::expected<void, core::Error> undo(scene::Scene& scene);
    [[nodiscard]] std::expected<void, core::Error> redo(scene::Scene& scene);

    // What the menu shows after "Undo" / "Redo" ("" when there is nothing).
    [[nodiscard]] std::string undo_label() const;
    [[nodiscard]] std::string redo_label() const;
    [[nodiscard]] bool can_undo() const { return recording_ && stack.can_undo(); }
    [[nodiscard]] bool can_redo() const { return recording_ && stack.can_redo(); }
    [[nodiscard]] bool is_clean() const { return stack.is_clean(); }

    // What a property edit is called: "Rename", "Move", "Edit Point Light", or
    // "Edit <entity>" when several components changed.
    [[nodiscard]] static std::string describe_edit(const scene::EntityValues& before,
                                                   const scene::EntityValues& after);

private:
    void sync_loads(scene::Scene& scene);

    bool          recording_ = false;
    bool          structural_this_frame_ = false;
    std::uint64_t seen_loads_ = 0;
    bool          synced_ = false;
};

} // namespace engine::editor::shell
