#include "engine/scene/scene_snapshot.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"

namespace engine::scene {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// The scene structure no codec owns: the hierarchy (Name is set and
// Parent / Children rebuilt by Duplicate itself), and the bindings the mesh,
// primitive and dynamic-mesh components resolve to (MeshRenderer, and
// SkinnedMesh for a skinned glTF mesh).
template <typename T>
void copy_all(const entt::registry& from, entt::registry& to) {
    for (const auto [e, component] : from.view<const T>().each()) to.emplace<T>(e, component);
}

void copy_structure(const entt::registry& from, entt::registry& to) {
    copy_all<scene::Name>(from, to);
    copy_all<scene::Parent>(from, to);
    copy_all<scene::Children>(from, to);
    copy_all<scene::MeshRenderer>(from, to);
    copy_all<scene::SkinnedMesh>(from, to);
}

template <typename T>
void duplicate_one(entt::registry& r, entt::entity source, entt::entity copy) {
    if (const T* c = r.try_get<T>(source)) {
        const T value = *c; // copy first: emplacing may move the pool
        r.emplace_or_replace<T>(copy, value);
    }
}

// Every registered component, through its codec's snapshot hook (or, for an
// exact snapshot, its copy hook).
void copy_components(const entt::registry& from, entt::registry& to, SnapshotMode mode) {
    const ComponentRegistry& components = component_registry();
    for (std::size_t i = 0; i < components.size(); ++i) {
        const ComponentCodec& c = components.at(i);
        if (mode == SnapshotMode::exact && c.copy) {
            c.copy(from, to);
        } else {
            c.snapshot(from, to);
        }
    }
}

} // namespace

SceneSnapshot capture_scene(const scene::Scene& scene, SnapshotMode mode) {
    const entt::registry& r = scene.registry();
    SceneSnapshot snap;
    snap.mode = mode;

    // Every live entity, so even component-less ones survive the round trip,
    // created with the same identifiers in the snapshot's registry.
    for (const entt::entity e : r.view<entt::entity>()) {
        snap.entities.push_back(e);
        (void)snap.components.create(e);
    }
    copy_structure(r, snap.components);
    copy_components(r, snap.components, mode);
    snap.physics_settings = scene::physics_settings(r);
    snap.audio_mix = scene::audio_mix(r);
    return snap;
}

EntitySnapshot capture_entities(const scene::Scene& scene, std::span<const entt::entity> entities,
                                std::span<const entt::entity> linked) {
    const entt::registry& r = scene.registry();
    EntitySnapshot snap;
    snap.entities.reserve(entities.size());
    const ComponentRegistry& components = component_registry();
    for (const entt::entity e : entities) {
        if (!r.valid(e) || snap.components.valid(e)) continue; // dead, or listed twice
        snap.entities.push_back(e);
        (void)snap.components.create(e);
        // Name, Parent, Children, MeshRenderer, SkinnedMesh: as copy_structure.
        if (const auto* v = r.try_get<scene::Name>(e)) snap.components.emplace<scene::Name>(e, *v);
        if (const auto* v = r.try_get<scene::Parent>(e)) snap.components.emplace<scene::Parent>(e, *v);
        if (const auto* v = r.try_get<scene::Children>(e)) {
            snap.components.emplace<scene::Children>(e, *v);
        }
        if (const auto* v = r.try_get<scene::MeshRenderer>(e)) {
            snap.components.emplace<scene::MeshRenderer>(e, *v);
        }
        if (const auto* v = r.try_get<scene::SkinnedMesh>(e)) {
            snap.components.emplace<scene::SkinnedMesh>(e, *v);
        }
        for (std::size_t i = 0; i < components.size(); ++i) {
            const ComponentCodec& c = components.at(i);
            if (c.copy_entity) c.copy_entity(r, snap.components, e);
        }
    }
    for (const entt::entity e : linked) {
        if (!r.valid(e) || snap.components.valid(e)) continue; // dead, or captured whole
        const bool listed = std::ranges::any_of(
            snap.links, [e](const EntitySnapshot::Links& l) { return l.entity == e; });
        if (listed) continue;
        EntitySnapshot::Links l;
        l.entity = e;
        if (const auto* v = r.try_get<scene::Parent>(e)) l.parent = *v;
        if (const auto* v = r.try_get<scene::Children>(e)) l.children = *v;
        snap.links.push_back(std::move(l));
    }
    return snap;
}

std::expected<void, core::Error> restore_entities(scene::Scene& scene,
                                                  const EntitySnapshot& snapshot,
                                                  std::span<const entt::entity> touched) {
    entt::registry& r = scene.registry();
    for (const entt::entity e : touched) {
        if (r.valid(e)) r.destroy(e);
    }
    // The identifiers are free again (destroyed just now, or never live in
    // this registry's state): create(hint) takes them with their versions.
    // Something else may have taken one since the edit was recorded.
    for (const entt::entity e : snapshot.entities) {
        const entt::entity made = r.create(e);
        if (made != e) {
            r.destroy(made);
            return fail("cannot restore entity " + std::to_string(static_cast<std::uint32_t>(e)) +
                        ": its identifier was reused");
        }
    }
    copy_structure(snapshot.components, r);
    copy_components(snapshot.components, r, SnapshotMode::exact);
    for (const EntitySnapshot::Links& l : snapshot.links) {
        if (!r.valid(l.entity)) continue; // gone: nothing to link
        if (l.parent) {
            r.emplace_or_replace<scene::Parent>(l.entity, *l.parent);
        } else {
            r.remove<scene::Parent>(l.entity);
        }
        if (l.children) {
            r.emplace_or_replace<scene::Children>(l.entity, *l.children);
        } else {
            r.remove<scene::Children>(l.entity);
        }
        mark_component_changed(r, l.entity);
    }
    return {};
}

void restore_scene(scene::Scene& scene, const SceneSnapshot& snapshot) {
    entt::registry& r = scene.registry();
    r.clear();
    // Stop reverts the whole scene: readers re-read it (A11.2).
    if (auto* log = change_log(r)) log->scene_loaded();

    // create(hint) honours both id and version when the identifier is free —
    // guaranteed here because the registry was just cleared and re-created
    // identifiers come back exactly as captured.
    for (const entt::entity e : snapshot.entities) {
        (void)r.create(e);
    }
    copy_structure(snapshot.components, r);
    copy_components(snapshot.components, r, snapshot.mode);
    scene::physics_settings_mut(r) = snapshot.physics_settings; // gravity set during play reverts
    scene::audio_mix_mut(r) = snapshot.audio_mix;               // and so does the mix
}

namespace {

// Clones `source` onto a new entity named `name` under `parent` (entt::null:
// a root): every component the snapshot copies except the hierarchy links,
// each codec resetting what the copy must not share. The copy is created
// straight under its destination, so no other entity's Children change on
// the way (no spurious change-log events on the source tree).
entt::entity duplicate_entity_under(scene::Scene& scene, entt::entity source, entt::entity parent,
                                    std::string name) {
    entt::registry& r = scene.registry();
    const entt::entity copy = scene.create_entity(std::move(name));
    duplicate_one<scene::MeshRenderer>(r, source, copy);
    duplicate_one<scene::SkinnedMesh>(r, source, copy);
    // Every registered component; each codec resets what the copy must not
    // share with its source.
    const ComponentRegistry& components = component_registry();
    for (std::size_t i = 0; i < components.size(); ++i) components.at(i).duplicate(r, source, copy);
    if (parent != entt::null) (void)scene.set_parent(copy, parent);
    return copy;
}

[[nodiscard]] entt::entity parent_of(const entt::registry& r, entt::entity e) {
    const auto* p = r.try_get<scene::Parent>(e);
    return p != nullptr ? p->entity : entt::null;
}

} // namespace

entt::entity duplicate_entity(scene::Scene& scene, entt::entity source) {
    entt::registry& r = scene.registry();
    if (!r.valid(source)) return entt::null;
    std::string label;
    if (const auto* name = r.try_get<scene::Name>(source); name != nullptr && !name->value.empty()) {
        label = name->value;
    } else {
        label = "entity " + std::to_string(static_cast<std::uint32_t>(source));
    }
    return duplicate_entity_under(scene, source, parent_of(r, source), label + " copy");
}

std::vector<entt::entity> duplicate_tree(scene::Scene& scene, entt::entity source, bool recursive,
                                         std::size_t max_entities) {
    entt::registry& r = scene.registry();
    std::vector<entt::entity> copies;
    if (!r.valid(source) || max_entities == 0) return copies;

    // The source tree breadth-first with each node's parent index, read
    // before anything is created (cycle-safe: a node is visited once).
    struct Node {
        entt::entity source;
        std::size_t  parent; // index into `nodes`; unused for the root
    };
    std::vector<Node> nodes{{source, 0}};
    std::unordered_set<entt::entity> seen{source};
    for (std::size_t i = 0; recursive && i < nodes.size() && nodes.size() < max_entities; ++i) {
        const auto* kids = r.try_get<scene::Children>(nodes[i].source);
        if (kids == nullptr) continue;
        for (const entt::entity c : kids->entities) {
            if (nodes.size() >= max_entities) break;
            if (r.valid(c) && seen.insert(c).second) nodes.push_back({c, i});
        }
    }

    copies.reserve(nodes.size());
    std::unordered_map<entt::entity, entt::entity> copy_of;
    copy_of.reserve(nodes.size());
    copies.push_back(duplicate_entity(scene, source));
    copy_of.emplace(source, copies.front());
    for (std::size_t i = 1; i < nodes.size(); ++i) {
        // Inside a copied tree each entity keeps its own name.
        const auto* n = r.try_get<scene::Name>(nodes[i].source);
        const entt::entity copy = duplicate_entity_under(scene, nodes[i].source, copies[nodes[i].parent],
                                                         n != nullptr ? n->value : std::string());
        copies.push_back(copy);
        copy_of.emplace(nodes[i].source, copy);
    }

    // Joints between members of the tree (a door hinged to its frame, a
    // chain, a ragdoll) connect the copies to each other; joints to
    // entities outside the tree (a wall) keep their target. The joint codec's
    // duplicate hook already reset the copies' constraint handles.
    for (const entt::entity copy : copies) {
        auto* joint = r.try_get<scene::Joint>(copy);
        if (joint == nullptr || joint->target == entt::null) continue;
        if (const auto it = copy_of.find(joint->target); it != copy_of.end()) {
            joint->target = it->second;
            joint->constraint = scene::Joint{}.constraint;
        }
    }
    return copies;
}

std::expected<void, core::Error> run_scene_snapshot_self_test() {
    scene::Scene scene;
    entt::registry& r = scene.registry();

    // A small hierarchy with values to verify.
    const entt::entity parent = scene.create_entity("parent");
    const entt::entity child = scene.create_entity("child");
    scene.set_parent(child, parent);
    r.get<scene::Transform>(parent).local = glm::translate(glm::mat4(1.0F), {1.0F, 2.0F, 3.0F});
    r.emplace<scene::Collider>(parent, scene::ColliderShape::sphere, glm::vec3(0.75F),
                               glm::vec3(0.0F));
    r.emplace<scene::RigidBody>(parent, scene::BodyMotion::dynamic, 2.5F);
    r.emplace<scene::PointLight>(child, glm::vec3(1.0F, 0.5F, 0.25F), 7.0F, 1200.0F);
    {
        scene::Terrain terrain;
        terrain.params.seed = 99;
        terrain.regenerate = false; // restored as-is: tiles persist across Stop
        r.emplace<scene::Terrain>(parent, terrain);
    }

    const SceneSnapshot snap = capture_scene(scene);

    // Simulate a destructive play session: move, retype, destroy, create.
    r.get<scene::Transform>(parent).local = glm::mat4(1.0F);
    r.get<scene::RigidBody>(parent).body = 42;
    r.destroy(child);
    const entt::entity intruder = scene.create_entity("intruder");
    (void)intruder;

    restore_scene(scene, snap);

    if (!r.valid(parent) || !r.valid(child)) {
        return fail("snapshot self-test: original entities did not come back");
    }
    if (r.view<scene::Transform>().size() != 2) {
        return fail("snapshot self-test: play-created entity survived the restore");
    }
    const auto* name = r.try_get<scene::Name>(child);
    if (name == nullptr || name->value != "child") {
        return fail("snapshot self-test: child name lost");
    }
    const auto* p = r.try_get<scene::Parent>(child);
    if (p == nullptr || p->entity != parent) {
        return fail("snapshot self-test: hierarchy link broken (entity id not preserved)");
    }
    if (r.get<scene::Transform>(parent).local[3][0] != 1.0F) {
        return fail("snapshot self-test: transform value not restored");
    }
    if (r.get<scene::RigidBody>(parent).body != 0xFFFFFFFFU) {
        return fail("snapshot self-test: rigid body handle not restored");
    }
    if (r.get<scene::Collider>(parent).shape != scene::ColliderShape::sphere) {
        return fail("snapshot self-test: collider not restored");
    }
    const auto* terrain = r.try_get<scene::Terrain>(parent);
    if (terrain == nullptr || terrain->params.seed != 99) {
        return fail("snapshot self-test: terrain component lost across play/stop");
    }
    return {};
}

} // namespace engine::scene
