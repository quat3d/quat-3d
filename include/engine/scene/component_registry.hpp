#pragma once

// The component registry (ROADMAP S9): the table behind the component JSON
// codec (component_json.hpp). Each codec component registers one
// ComponentCodec; encode_components / component_names / apply_component /
// remove_component and component_infos() dispatch through the registry, so
// a new component is one new file that registers itself, never an edit to a
// central list.
//
// Engine components live one per file in src/scene/codec/<name>.cpp, each
// defining engine::scene::codec::register_<name>(ComponentRegistry&); the
// build generates the call list from that directory
// (cmake/QuatRegistration.cmake). Game modules (G17.1) add theirs at boot.
//
// The registry is filled at startup on the main thread, before scenes are
// loaded; spans and pointers it returns stay valid until the next add() or
// remove().

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <entt/entity/registry.hpp>
#include <nlohmann/json_fwd.hpp>

#include "engine/core/error.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/field_table.hpp"

namespace engine::scene {

struct ComponentCodec {
    // The JSON key: lowercase letters, digits and '_', starting with a letter.
    std::string name{};
    std::string summary{}; // one line, for tool / API listings
    bool        addable = true;  // false: edit-only or read-only
    bool        writable = true; // false: read-only (encode only; needs no apply)
    // Canonical position (ascending; ties keep registration order). Scene
    // files, scripts and listings visit components in this order, so a
    // component that refers to another one sorts after it. Engine components
    // use 100..9999, each its own value (src/scene/codec/README.md); game
    // components default after every engine one.
    std::int32_t order = k_default_order;
    // Components this one must come after: those its apply reads or refers
    // to. Declared here, next to the order, rather than in a central list;
    // the registry refuses an order that contradicts it (either way round).
    std::vector<std::string> after{};

    // Whether the entity carries the component (as the codec sees it: an
    // empty material override counts as absent). Required.
    std::function<bool(const entt::registry&, entt::entity)> has{};
    // Optional: the entt pool holding (at least) every entity has() accepts,
    // or nullptr while the pool does not exist. Queries (scene_query.hpp)
    // walk the smallest such pool instead of every entity. typed_codec<T>
    // sets T's pool whenever it also supplies has().
    std::function<const entt::sparse_set*(const entt::registry&)> storage{};
    // Its JSON. Called only when has() is true. Required.
    std::function<nlohmann::json(const entt::registry&, entt::entity, const EncodeOptions&)> encode{};
    // Add or merge-update from JSON (see apply_component). Required when writable.
    std::function<std::expected<void, core::Error>(entt::registry&, entt::entity,
                                                   const nlohmann::json&, bool strict)>
        apply{};
    // Remove it and what it implies; returns whether it was there. Null: the
    // component cannot be removed (transform).
    std::function<bool(entt::registry&, entt::entity)> remove{};

    // How the editor copies the component (ROADMAP S9.7.2). Required: a
    // registered component is part of Play/Stop and Duplicate with no list
    // to edit. typed_codec<T> fills both by copying T; a codec that owns
    // more types (a resolved runtime part) adds them with add_copy_hooks.
    // Copies every instance in `from` onto the same entity in `to`: Play
    // copies the scene into its snapshot, Stop copies the snapshot back.
    std::function<void(const entt::registry& from, entt::registry& to)> snapshot{};
    // As `snapshot`, but exact: session state included (the snapshot's
    // resets are not applied). An atomic remote batch's rollback restores
    // the scene with it, so a playing audio preview keeps playing
    // (SnapshotMode::exact). add_copy_hooks fills it; unset, `snapshot` serves.
    std::function<void(const entt::registry& from, entt::registry& to)> copy{};
    // As `copy`, for one entity: copies `e`'s component, when it has one, from
    // `from` onto the same entity in `to` (the undo history snapshots just the
    // entities an edit touches). add_copy_hooks fills it.
    std::function<void(const entt::registry& from, entt::registry& to, entt::entity e)> copy_entity{};
    // Copies `source`'s component, when it has one, onto `copy` in the same
    // registry (the editor's Duplicate).
    std::function<void(entt::registry&, entt::entity source, entt::entity copy)> duplicate{};

    // Optional: the component's JSON Schema (scene.components reports it) and
    // its field table (the editor draws inspector rows from it). Components
    // described by a field table (engine::game::ComponentFields) have both.
    std::shared_ptr<const nlohmann::json> schema{};
    std::shared_ptr<const FieldTable>     fields{};

    static constexpr std::int32_t k_default_order = 100'000;
};

class ComponentRegistry {
public:
    ComponentRegistry();
    ~ComponentRegistry();
    ComponentRegistry(const ComponentRegistry&) = delete;
    ComponentRegistry& operator=(const ComponentRegistry&) = delete;

    // Registers `codec`. Refuses an invalid or duplicate name, a codec
    // missing a required function, and an order that puts it before a
    // component it lists in `after` (or after one that lists it), with a
    // message naming the problem.
    [[nodiscard]] std::expected<void, core::Error> add(ComponentCodec codec);
    // Unregisters `name` (tests, and modules that registered it); false when unknown.
    bool remove(std::string_view name);

    // Every component, in canonical order.
    [[nodiscard]] std::span<const ComponentInfo> infos() const { return infos_; }
    [[nodiscard]] std::size_t size() const { return infos_.size(); }
    [[nodiscard]] const ComponentCodec* find(std::string_view name) const;
    // The codec at canonical position `index` (< size()).
    [[nodiscard]] const ComponentCodec& at(std::size_t index) const;

private:
    void rebuild_infos();

    std::vector<std::unique_ptr<ComponentCodec>> codecs_; // canonical order
    std::vector<ComponentInfo>                   infos_;  // views into codecs_
};

// The process-wide registry the codec functions use, holding the engine's
// components from the first call on.
[[nodiscard]] ComponentRegistry& component_registry();

// Registers the engine's own components (src/scene/codec/*.cpp) into
// `registry`: what component_registry() starts with.
[[nodiscard]] std::expected<void, core::Error> register_engine_components(ComponentRegistry& registry);

// Names of the engine component files the build generated registration for
// (the stems of src/scene/codec/*.cpp), sorted: the registration's own record
// of what it found, for tests.
[[nodiscard]] std::span<const std::string_view> engine_component_sources();

// State a copy of T must not keep: each reset (when set) runs on the copy,
// never on the live component.
template <typename T>
struct CopyResets {
    // On the snapshot's copy: what belongs to the session that made it (a
    // sound handle), so Stop brings back the component as authored.
    void (*snapshot)(T&) = nullptr;
    // On a duplicate: handles the copy must not share with its source (a
    // physics body); the systems create the copy's own.
    void (*duplicate)(T&) = nullptr;
};

// Adds copying T to `codec`'s snapshot and duplicate hooks, after whatever
// they already copy.
template <typename T>
void add_copy_hooks(ComponentCodec& codec, CopyResets<T> resets = {});

// A codec for component type T whose presence is `all_of<T>` and whose
// removal is `remove<T>`: fills `has` and `remove` when unset, and adds T's
// copy hooks (with `resets`).
template <typename T>
[[nodiscard]] ComponentCodec typed_codec(ComponentCodec codec, CopyResets<T> resets = {});

template <typename T>
void add_copy_hooks(ComponentCodec& codec, CopyResets<T> resets) {
    // Copies one instance; empty (tag) types have no value to copy.
    const auto put = [](entt::registry& to, entt::entity e, const T* value, void (*reset)(T&)) {
        if constexpr (std::is_empty_v<T>) {
            (void)value;
            (void)reset;
            to.emplace_or_replace<T>(e);
        } else {
            T copy = *value; // copied first: emplacing may move the pool's storage
            if (reset != nullptr) reset(copy);
            to.emplace_or_replace<T>(e, std::move(copy));
        }
    };
    codec.snapshot = [prev = std::move(codec.snapshot), put, reset = resets.snapshot](
                         const entt::registry& from, entt::registry& to) {
        if (prev) prev(from, to);
        const auto view = from.view<const T>();
        for (const entt::entity e : view) {
            if constexpr (std::is_empty_v<T>) {
                put(to, e, nullptr, reset);
            } else {
                put(to, e, &view.template get<const T>(e), reset);
            }
        }
    };
    codec.copy = [prev = std::move(codec.copy), put](const entt::registry& from,
                                                      entt::registry& to) {
        if (prev) prev(from, to);
        const auto view = from.view<const T>();
        for (const entt::entity e : view) {
            if constexpr (std::is_empty_v<T>) {
                put(to, e, nullptr, nullptr);
            } else {
                put(to, e, &view.template get<const T>(e), nullptr);
            }
        }
    };
    codec.copy_entity = [prev = std::move(codec.copy_entity), put](
                            const entt::registry& from, entt::registry& to, entt::entity e) {
        if (prev) prev(from, to, e);
        if (!from.all_of<T>(e)) return;
        if constexpr (std::is_empty_v<T>) {
            put(to, e, nullptr, nullptr);
        } else {
            put(to, e, &from.get<T>(e), nullptr);
        }
    };
    codec.duplicate = [prev = std::move(codec.duplicate), put, reset = resets.duplicate](
                          entt::registry& r, entt::entity source, entt::entity copy) {
        if (prev) prev(r, source, copy);
        if (!r.all_of<T>(source)) return;
        if constexpr (std::is_empty_v<T>) {
            put(r, copy, nullptr, reset);
        } else {
            put(r, copy, &r.get<T>(source), reset);
        }
    };
}

template <typename T>
ComponentCodec typed_codec(ComponentCodec codec, CopyResets<T> resets) {
    if (!codec.has) {
        codec.has = [](const entt::registry& r, entt::entity e) { return r.all_of<T>(e); };
        if (!codec.storage) {
            codec.storage = [](const entt::registry& r) -> const entt::sparse_set* {
                return r.storage<T>();
            };
        }
    }
    if (!codec.remove) {
        codec.remove = [](entt::registry& r, entt::entity e) { return r.remove<T>(e) > 0; };
    }
    add_copy_hooks<T>(codec, resets);
    return codec;
}

} // namespace engine::scene
