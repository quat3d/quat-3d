#include "engine/scene/edit_history.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <utility>

#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"

namespace engine::scene {

namespace {

// "point_light" -> "Point Light".
std::string friendly(std::string_view codec_name) {
    std::string out;
    bool start = true;
    for (const char c : codec_name) {
        if (c == '_') {
            out += ' ';
            start = true;
        } else {
            out += start ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
            start = false;
        }
    }
    return out;
}

[[nodiscard]] std::uint64_t scene_loads(Scene& scene) {
    const SceneChangeLog* log = change_log(scene.registry());
    return log != nullptr ? log->scene_loads() : 0;
}

} // namespace

void EditHistory::sync_loads(Scene& scene) { seen_loads_ = scene_loads(scene); }

// Undo and redo act on entity ids and snapshots of the scene they were
// recorded in: after a load nobody has told this history about (a remote
// scene.load earlier in the same frame) they would overwrite the new scene.
std::expected<void, core::Error> EditHistory::check_scene(Scene& scene) {
    if (!recording_) {
        return std::unexpected(core::Error{"undo and redo are unavailable while the scene plays"});
    }
    if (synced_ && scene_loads(scene) != seen_loads_) {
        (void)stack.clear();
        seen_loads_ = scene_loads(scene);
        return std::unexpected(core::Error{"the scene was replaced: the undo history was cleared"});
    }
    return {};
}

void EditHistory::begin_frame(Scene* scene, bool recording, bool scene_swap_expected) {
    recording_ = recording && scene != nullptr;
    structural_this_frame_ = false;
    if (scene == nullptr) {
        synced_ = false;
        return;
    }
    const std::uint64_t loads = scene_loads(*scene);
    if (!synced_) {
        seen_loads_ = loads;
        synced_ = true;
        return;
    }
    if (loads != seen_loads_) {
        // While playing nothing is recorded and Stop puts the edited scene
        // back (same ids), so a load there (gameplay, a script reload) leaves
        // the history valid: only note it.
        if (!recording_) {
            seen_loads_ = loads;
            return;
        }
        // A load or swap the editor did not make: the entities the history
        // names may be gone (and a snapshot restore would overwrite the new
        // scene), so forget it. Play / Stop swap the scene and put it back.
        if (!scene_swap_expected) (void)stack.clear();
        seen_loads_ = loads;
    }
}

void EditHistory::reset() {
    (void)stack.clear();
    // The scene is being replaced: the next frame re-reads the load counter.
    synced_ = false;
}

PendingPropertyEdit EditHistory::begin_property_edit(Scene& scene, entt::entity entity,
                                                    bool armed) {
    PendingPropertyEdit pending;
    if (!recording() || !armed || entity == entt::null || !scene.registry().valid(entity)) {
        return pending;
    }
    pending.scene = &scene;
    pending.entity = entity;
    pending.before = capture_entity_values(scene, entity);
    pending.active = pending.before.exists;
    return pending;
}

void EditHistory::end_property_edit(PendingPropertyEdit& pending, std::uint64_t merge_target) {
    if (!pending.active) return;
    pending.active = false;
    if (structural_this_frame_ || !recording()) return;
    EntityValues after = capture_entity_values(*pending.scene, pending.entity);
    if (!after.exists || after == pending.before) return;
    std::string label = describe_edit(pending.before, after);
    (void)stack.record(make_entity_edit(*pending.scene, pending.entity, std::move(label),
                                               std::move(pending.before), std::move(after),
                                               merge_target));
}

PendingSceneEdit EditHistory::begin_scene_edit(Scene& scene) {
    PendingSceneEdit pending;
    if (!recording()) return pending;
    pending.scene = &scene;
    pending.before = capture_scene(scene, SnapshotMode::exact);
    pending.active = true;
    return pending;
}

void EditHistory::end_scene_edit(PendingSceneEdit& pending, std::string label, bool commit,
                                 bool editor_frame) {
    if (!pending.active) return;
    pending.active = false;
    if (!commit || !recording()) return;
    if (editor_frame) structural_this_frame_ = true;
    SceneSnapshot after = capture_scene(*pending.scene, SnapshotMode::exact);
    (void)stack.record(make_scene_edit(*pending.scene, std::move(label),
                                              std::move(pending.before), std::move(after)));
    stack.seal();
}

void EditHistory::record_rename(Scene& scene, entt::entity entity, std::string_view before,
                                std::string_view after) {
    if (!recording() || before == after) return;
    structural_this_frame_ = true; // the frame's property scope must not record it again
    EntityValues now = capture_entity_values(scene, entity);
    if (!now.exists) return;
    EntityValues was = now;
    was.name = std::string(before);
    (void)stack.record(make_entity_edit(scene, entity, "Rename", std::move(was), std::move(now)));
    stack.seal();
}

std::expected<void, core::Error> EditHistory::undo(Scene& scene) {
    if (auto stale = check_scene(scene); !stale) return stale;
    auto r = stack.undo();
    sync_loads(scene);
    return r;
}

std::expected<void, core::Error> EditHistory::redo(Scene& scene) {
    if (auto stale = check_scene(scene); !stale) return stale;
    auto r = stack.redo();
    sync_loads(scene);
    return r;
}

std::string EditHistory::undo_label() const { return std::string(stack.undo_label()); }
std::string EditHistory::redo_label() const { return std::string(stack.redo_label()); }

std::string EditHistory::describe_edit(const EntityValues& before,
                                      const EntityValues& after) {
    std::set<std::string> changed;
    for (auto it = before.components.begin(); it != before.components.end(); ++it) {
        const auto other = after.components.find(it.key());
        if (other == after.components.end() || *other != it.value()) changed.insert(it.key());
    }
    for (auto it = after.components.begin(); it != after.components.end(); ++it) {
        if (!before.components.contains(it.key())) changed.insert(it.key());
    }
    const bool renamed = before.name != after.name;
    if (changed.empty()) return renamed ? "Rename" : "Edit";
    if (changed.size() == 1 && !renamed) {
        const std::string& key = *changed.begin();
        if (key == "transform") return "Transform";
        return "Edit " + friendly(key);
    }
    return "Edit " + (after.name.empty() ? std::string("entity") : after.name);
}

} // namespace engine::scene
