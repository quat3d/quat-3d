#pragma once

// Scene change log (ROADMAP A11.2).
//
// Collects what changed in a scene during one frame — entities created or
// destroyed, components written, the scene replaced, the editor selection,
// scripts and material shaders changed through the engine — and flushes it
// once per frame into the engine event ring (engine/core/event_ring.hpp),
// where `events.poll` and quat-mcp's resource subscriptions read it.
//
// Coalesced and bounded, so a big edit cannot flood the ring:
// - at most one event per entity and frame (created wins over changed;
//   created then destroyed in the same frame leaves nothing);
// - a frame that touches more than `entity_budget` entities flushes one
//   `scene_changed` event (with the count) instead of per-entity events;
// - a scene load or Play / Stop swap flushes one `scene_loaded` event, which
//   supersedes the frame's entity events.
//
// The log lives in the registry's context (registry.ctx()), so the free
// functions that write components (the codec's apply_component /
// remove_component) reach it without a Scene; Scene's constructor attaches
// it. Entity creation and destruction are seen through entt signals on
// Transform (every scene node has one), renames through Name updates, all
// connected as free functions so a moved registry keeps working.
// Scene::set_parent reports the child and both parents. Writes that bypass
// the codec (editor widgets, the viewport gizmo, in-place renames, dynamic
// mesh store writes from the remote methods: mark_dynamic_mesh_users)
// report themselves with mark_component_changed. Not reported, by design: the
// simulation's own continuous writes (physics and animation syncing
// Transform, script set_position / velocity, script and game-module dynamic
// mesh store writes, the world clock, season and
// weather systems advancing time): they change every frame and are read with
// debug_watch / physics_get / time.get / season.get. The season system does
// report its discrete transitions (a new season, year, local day or weather
// period: a few per in-game day). Main thread only, like the registry.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/core/event_ring.hpp"

namespace engine::scene {

class SceneChangeLog {
public:
    // Entities one frame may report individually.
    static constexpr std::size_t default_entity_budget = 256;
    // Component bit for components past bit 62 (and the bit count).
    static constexpr unsigned other_component_bit = 63;

    void entity_created(entt::entity entity);
    void entity_destroyed(entt::entity entity);
    // `component` is a codec name (scene::component_infos()); empty = not
    // known (the event then carries no component bits).
    void component_changed(entt::entity entity, std::string_view component);
    void scene_loaded();
    // How many times the scene was loaded or swapped (a load, Play / Stop, an
    // atomic batch's rollback): a counter the undo stack compares to know the
    // entities it refers to may be gone.
    [[nodiscard]] std::uint64_t scene_loads() const { return loads_; }
    // Counts every entity creation / destruction, component change and load:
    // a caller compares it before and after an operation to learn whether the
    // scene changed at all (the undo history skips an operation that did not).
    [[nodiscard]] std::uint64_t change_count() const { return changes_; }
    void selection_changed(entt::entity selected);
    // A script or a material shader changed (created, edited or deleted).
    void file_changed(core::EventKind kind);
    // A one-off event (script_error, play / sim state, bt_status): never
    // coalesced, flushed after the frame's changes in the order noted, at
    // most `notes_per_frame` per frame (the rest count as dropped).
    void note(core::EventKind kind, std::uint32_t entity, std::uint64_t value);
    static constexpr std::size_t notes_per_frame = 512;

    [[nodiscard]] bool empty() const;

    // Push this frame's changes into `ring` (all stamped `time_s`) and start
    // a new frame. Returns the number of events pushed.
    std::size_t flush(core::EventRing& ring, double time_s,
                      std::size_t entity_budget = default_entity_budget);

    // The component bit of codec component `name` (0 for an unknown name).
    [[nodiscard]] static std::uint64_t component_bit(std::string_view name);

private:
    struct EntityChange {
        bool          created = false;
        bool          destroyed = false;
        bool          changed = false;
        std::uint64_t components = 0;
    };

    EntityChange& touch(entt::entity entity);

    std::unordered_map<std::uint32_t, EntityChange> entities_;
    std::vector<std::uint32_t>                      order_; // first-touch order
    bool                                            loaded_ = false;
    std::uint64_t                                   loads_ = 0;
    std::uint64_t                                   changes_ = 0;
    bool                                            selection_dirty_ = false;
    std::uint32_t                                   selection_ = core::Event::no_entity;
    bool                                            scripts_ = false;
    bool                                            shaders_ = false;
    struct Note {
        core::EventKind kind;
        std::uint32_t   entity;
        std::uint64_t   value;
    };
    std::vector<Note>                               notes_;
    std::size_t                                     dropped_notes_ = 0;
};

// Put a SceneChangeLog into `registry`'s context (if it has none) and watch
// Transform construction / destruction for entity creation and removal.
void attach_change_log(entt::registry& registry);

// The registry's change log, or nullptr when none is attached.
[[nodiscard]] SceneChangeLog* change_log(entt::registry& registry);

// Record that `entity`'s component `component` (codec name; empty = not
// known) was written, when the registry has a change log.
void mark_component_changed(entt::registry& registry, entt::entity entity,
                            std::string_view component = {});

// One part of the scene's environment: an entity and the codec name of the
// component an environment write can move on it.
struct EnvironmentPart {
    entt::entity     entity;
    std::string_view component;
};

// The world clock, its sun light, the season (and its climate) and the
// weather, those that exist.
[[nodiscard]] std::vector<EnvironmentPart> environment_parts(const entt::registry& registry);

// Record an environment write: time.set / time.skip, season.set,
// weather.set, the Lua tables sharing their control surface and the editor's
// environment panels write directly and can move every environment part, so
// all of them are reported. The clock, season and weather systems advancing
// time are simulation: only the season system's discrete transitions are
// reported (season_system).
void mark_environment_changed(entt::registry& registry);

} // namespace engine::scene
