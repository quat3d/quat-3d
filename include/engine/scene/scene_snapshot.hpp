#pragma once

// Scene snapshot for play mode (Phase 9.9): the editor's Play/Stop and the
// non-editor game's play sessions (app PlayMode), and the editor's Duplicate.
//
// capture() copies every entity and every component into a registry of its own;
// restore() clears the registry and rebuilds it with the EXACT same entity
// identifiers (entt's create(hint) honours id + version on a fresh registry),
// so stored entt::entity references — Parent/Children, the editor selection —
// stay valid across a play/stop round trip.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/core/error.hpp"
#include "engine/scene/audio_mix.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/physics_settings.hpp"

namespace engine::scene {

class Scene;

// What Play/Stop and Duplicate copy (ROADMAP S9.7.2): every registered
// component (engine and game-module codecs) through its codec's `snapshot`
// / `duplicate` hooks (component_registry.hpp), so a new component is
// covered with no list to edit, plus the hierarchy and the derived render
// bindings no codec owns: Name, Parent, Children, MeshRenderer and
// SkinnedMesh.
// Runtime-only tags (NetDriven) and caches the systems rebuild (SplineCache)
// are not copied.
// session: Play / Stop's copy, which leaves out what belongs to the session
// that made it (each codec's snapshot resets: an audio source's playing
// sound). exact: everything, for undoing an edit in place (an atomic remote
// batch's rollback), where the session goes on.
enum class SnapshotMode : std::uint8_t { session, exact };

struct SceneSnapshot {
    SnapshotMode mode = SnapshotMode::session;
    // Every live entity, in creation order.
    std::vector<entt::entity> entities;
    // Scene-level settings kept in the registry context (A10.1 gravity).
    scene::PhysicsSettings physics_settings{};
    scene::AudioMix        audio_mix{}; // A14.3 bus volumes and mutes
    // The copied components, on the same entity identifiers.
    entt::registry components;
};

// Copies the whole scene (all engine components) into a snapshot.
[[nodiscard]] SceneSnapshot capture_scene(const scene::Scene& scene,
                                         SnapshotMode mode = SnapshotMode::session);

// A copy of just some entities (exact mode): what the undo history keeps for
// an edit that touches a few, instead of the whole scene.
struct EntitySnapshot {
    // The hierarchy links of an entity whose own state an edit leaves alone
    // but whose Parent / Children it edits (the parent of a created entity).
    struct Links {
        entt::entity                 entity = entt::null;
        std::optional<scene::Parent> parent;
        std::optional<scene::Children> children;
    };
    std::vector<entt::entity> entities; // the live entities that were captured
    entt::registry            components;
    std::vector<Links>        links;
};

// Copies `entities` (invalid ones are skipped) with every component, exactly,
// and the Parent / Children of `linked` (entities skipped above or listed
// twice are ignored there): they are put back in place, never rebuilt.
[[nodiscard]] EntitySnapshot capture_entities(const scene::Scene& scene,
                                              std::span<const entt::entity> entities,
                                              std::span<const entt::entity> linked = {});

// Puts `touched` back as `snapshot` holds it: every live entity of `touched`
// is destroyed, then the snapshot's entities are recreated under their own
// identifiers (`snapshot.entities` must be a subset of `touched`), and the
// linked entities get their Parent / Children back. Entities outside
// `touched` are not touched, nor is scene-level state. Fails, with the scene
// partly restored, when an identifier cannot be recreated (something else
// took it since).
[[nodiscard]] std::expected<void, core::Error>
restore_entities(scene::Scene& scene, const EntitySnapshot& snapshot,
                 std::span<const entt::entity> touched);

// Clears the registry and rebuilds it from the snapshot with identical entity
// identifiers. Anything created during play disappears; anything destroyed
// comes back.
void restore_scene(scene::Scene& scene, const SceneSnapshot& snapshot);

// Clones `source` onto a new sibling entity (same parent, name + " copy"):
// every component the snapshot copies except the hierarchy links, with the
// state a copy must not share reset by each codec's duplicate hook — physics
// body / character / dynamic-mesh handles (the systems create its own),
// audio sound handles and playback state, and the network id (reassigned on
// the next session start). Children are not cloned. Returns the copy
// (entt::null if `source` is invalid).
entt::entity duplicate_entity(scene::Scene& scene, entt::entity source);

// Clones `source` and, when `recursive`, its descendants (the remote
// `scene.duplicate`, issue #275): the root as
// duplicate_entity does (a sibling named "<name> copy"), each descendant
// through the same codec duplicate hooks under its copied parent, keeping its
// own name and its place among its siblings. The source's tree is read before
// anything is created, so the copies never include themselves. At most
// `max_entities` entities are copied (the rest of the tree is skipped).
// Returns the copies breadth-first, the root first; empty when `source` is
// invalid or `max_entities` is 0.
[[nodiscard]] std::vector<entt::entity> duplicate_tree(scene::Scene& scene, entt::entity source,
                                                       bool recursive, std::size_t max_entities);

// Round-trip self-test: capture, mutate/destroy/create, restore, verify the
// original entities (ids included) and component values are back.
[[nodiscard]] std::expected<void, core::Error> run_scene_snapshot_self_test();

} // namespace engine::scene
