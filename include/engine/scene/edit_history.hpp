#pragma once

// EditHistory — the undo history of a scene (ROADMAP E1.2, E1.3). It owns the
// core::CommandStack and turns what the editor and the remote endpoint do
// into commands (the application owns one; both record into it):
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
// No ImGui here: the editor's frame scope (src/editor/shell) only decides
// when to capture.

#include <cstdint>
#include <expected>
#include <string>
#include <span>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <entt/entity/entity.hpp>

#include "engine/core/command_stack.hpp"
#include "engine/core/error.hpp"
#include "engine/scene/entity_edit.hpp"
#include "engine/scene/scene_snapshot.hpp"

namespace engine::scene {

class Scene;

// The selected entity's values at the start of a frame, kept until the frame
// ends (inactive when nothing is being recorded).
struct PendingPropertyEdit {
    Scene*       scene = nullptr;
    entt::entity entity = entt::null;
    EntityValues before;
    bool         active = false;
    std::uint64_t changes = 0; // the scene's change count when `before` was read
};

// The scene before a structural edit: the whole scene, or just the entities
// the edit declared it may touch (`affected`; the ones it creates are found
// afterwards).
struct PendingSceneEdit {
    Scene*                    scene = nullptr;
    SceneSnapshot             before;           // whole-scene edits
    EntitySnapshot            before_affected;  // subtree edits
    std::vector<entt::entity> affected;
    std::vector<entt::entity> linked;           // only their Parent / Children change
    std::vector<entt::entity> ids_before;       // every live entity, to find the created ones
    bool                      subtree = false;
    bool                      active = false;
};

class EditHistory {
public:
    core::CommandStack stack;

    // Per frame, before anything draws. `recording` is false while the scene
    // plays. Detects a scene load or swap the editor did not make (the
    // history is cleared) and re-syncs after one it did (Play / Stop).
    void begin_frame(Scene* scene, bool recording, bool scene_swap_expected);

    // Property edits (see the file comment). `armed` says an edit can happen
    // this frame (input is active): a quiet frame captures nothing.
    [[nodiscard]] PendingPropertyEdit begin_property_edit(Scene& scene, entt::entity entity,
                                                          bool armed);
    // Records the edit when the values changed and no structural edit ran
    // this frame. `merge_target` is the active widget's id (0: never merge).
    void end_property_edit(PendingPropertyEdit& pending, std::uint64_t merge_target);

    // A structural edit: capture before, run the operation, then end with
    // `commit` true when it changed the scene (false: nothing to record).
    [[nodiscard]] PendingSceneEdit begin_scene_edit(Scene& scene);
    // As above for an edit that touches only `affected` (plus whatever it
    // creates): the entities it changes, destroys, or whose Children it
    // edits (a parent), listed before it runs. Only those are kept and put
    // back, so edits elsewhere survive an undo. An edit that changes an
    // entity it did not list is not undone there.
    // `linked`: entities whose own state the edit leaves alone but whose
    // Children (or Parent) it edits, such as the parent of a created entity:
    // they are put back in place, never destroyed and rebuilt.
    [[nodiscard]] PendingSceneEdit begin_scene_edit(Scene& scene,
                                                    std::span<const entt::entity> affected,
                                                    std::span<const entt::entity> linked = {});
    // `editor_frame`: the editor's per-frame property scope skips its edit for
    // the rest of the frame (the entity it watched may be gone). Remote calls
    // pass false: they run before the UI and are no part of its frame.
    void end_scene_edit(PendingSceneEdit& pending, std::string label, bool commit = true,
                        bool editor_frame = true);

    // A rename of one entity from the hierarchy (not necessarily selected).
    void record_rename(Scene& scene, entt::entity entity, std::string_view before,
                       std::string_view after);

    // While a scope is open, nothing nested inside it records: a batch records
    // itself as one step. Nests.
    class SuppressScope {
    public:
        explicit SuppressScope(EditHistory& history) : history_(&history) { ++history_->suppressed_; }
        ~SuppressScope() { --history_->suppressed_; }
        SuppressScope(const SuppressScope&) = delete;
        SuppressScope& operator=(const SuppressScope&) = delete;

    private:
        EditHistory* history_;
    };

    // The next property edit starts a new undo step.
    void seal() { stack.seal(); }

    // The document was saved / replaced.
    void mark_saved() { stack.mark_clean(); }
    void reset();

    // Undo / redo one step. They re-sync the scene-load counter, since
    // restoring a snapshot counts as a load the editor itself made. A failure
    // (an entity that is gone) is returned and leaves the history unchanged.
    [[nodiscard]] std::expected<void, core::Error> undo(Scene& scene);
    [[nodiscard]] std::expected<void, core::Error> redo(Scene& scene);

    // What the menu shows after "Undo" / "Redo" ("" when there is nothing).
    [[nodiscard]] std::string undo_label() const;
    [[nodiscard]] std::string redo_label() const;
    [[nodiscard]] bool can_undo() const { return recording_ && stack.can_undo(); }
    [[nodiscard]] bool can_redo() const { return recording_ && stack.can_redo(); }
    // Whether edits are being recorded now (the scene is edited, not played).
    [[nodiscard]] bool recording() const { return recording_ && suppressed_ == 0; }
    [[nodiscard]] bool is_clean() const { return stack.is_clean(); }

    // What a property edit is called: "Rename", "Move", "Edit Point Light", or
    // "Edit <entity>" when several components changed.
    [[nodiscard]] static std::string describe_edit(const EntityValues& before,
                                                   const EntityValues& after);

private:
    void sync_loads(Scene& scene);
    [[nodiscard]] std::expected<void, core::Error> check_scene(Scene& scene);

    bool          recording_ = false;
    int           suppressed_ = 0;
    bool          structural_whole_ = false;                 // this frame's edit was whole-scene
    std::unordered_set<entt::entity> structural_touched_;    // and these entities, if not
    // The selected entity's values as last read, valid while the scene's
    // change count equals `cache_changes_`: a quiet armed frame needs no capture.
    entt::entity  cache_entity_ = entt::null;
    EntityValues  cache_values_;
    std::uint64_t cache_changes_ = ~std::uint64_t{0};
    std::uint64_t seen_loads_ = 0;
    bool          synced_ = false;
};

} // namespace engine::scene
