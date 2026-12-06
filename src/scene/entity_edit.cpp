#include "engine/scene/entity_edit.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "engine/scene/component_json.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"

namespace engine::scene {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

class EntityEditCommand final : public core::Command {
public:
    EntityEditCommand(Scene& scene, entt::entity entity, std::string label, EntityValues before,
                      EntityValues after, std::uint64_t merge_target)
        : scene_(&scene), entity_(entity), label_(std::move(label)), before_(std::move(before)),
          after_(std::move(after)), merge_target_(merge_target) {
        keep_changed_components();
    }

    [[nodiscard]] std::expected<void, core::Error> apply() override {
        return restore_entity_values(*scene_, entity_, after_, changed_, !changed_.empty());
    }
    [[nodiscard]] std::expected<void, core::Error> revert() override {
        return restore_entity_values(*scene_, entity_, before_, changed_, !changed_.empty());
    }
    [[nodiscard]] std::string_view label() const override { return label_; }
    [[nodiscard]] std::size_t bytes() const override {
        return sizeof(*this) + label_.capacity() + before_.name.capacity() +
               after_.name.capacity() + before_.components.dump().size() +
               after_.components.dump().size();
    }
    // Edits of one entity with the same target merge: the type tag is this
    // class's, and the target is the caller's (entity and widget, hashed).
    [[nodiscard]] core::MergeId merge_id() const override {
        if (merge_target_ == 0) return {};
        return {&type_tag, merge_target_ ^ (static_cast<std::uint64_t>(entity_) * 0x9E3779B97F4A7C15ULL)};
    }
    // Safe: only a command with this class's type tag reaches absorb.
    void absorb(core::Command& next) override {
        auto& later = static_cast<EntityEditCommand&>(next);
        after_.name = std::move(later.after_.name);
        for (const std::string& name : later.changed_) {
            if (std::ranges::find(changed_, name) == changed_.end()) {
                // This command left it alone, so the later command's before
                // is the original value (absent: it did not exist).
                changed_.push_back(name);
                if (const auto it = later.before_.components.find(name);
                    it != later.before_.components.end()) {
                    before_.components[name] = *it;
                }
            }
            // The later edit's result wins (absent: it removed the component).
            if (const auto it = later.after_.components.find(name);
                it != later.after_.components.end()) {
                after_.components[name] = *it;
            } else {
                after_.components.erase(name);
            }
        }
        // A component that is back at its original value would still be
        // touched, harmlessly: restore skips one that already matches.
    }

private:
    // Non-const: identical constants can fold into one address (MSVC ICF).
    static inline char type_tag = 0;

    // Keeps only the components whose JSON differs between the two states
    // (and notes them in changed_): the rest are identical, so a revert or
    // re-apply need not carry or touch them.
    void keep_changed_components() {
        nlohmann::json before = nlohmann::json::object();
        nlohmann::json after = nlohmann::json::object();
        for (auto it = before_.components.begin(); it != before_.components.end(); ++it) {
            const auto other = after_.components.find(it.key());
            if (other == after_.components.end() || *other != it.value()) {
                before[it.key()] = it.value();
                changed_.push_back(it.key());
            }
        }
        for (auto it = after_.components.begin(); it != after_.components.end(); ++it) {
            const auto other = before_.components.find(it.key());
            if (other == before_.components.end()) {
                changed_.push_back(it.key());
            }
            if (other == before_.components.end() || *other != it.value()) {
                after[it.key()] = it.value();
            }
        }
        before_.components = std::move(before);
        after_.components = std::move(after);
    }

    Scene*                   scene_;
    entt::entity             entity_;
    std::string              label_;
    EntityValues             before_; // the changed components only
    EntityValues             after_;
    std::uint64_t            merge_target_;
    std::vector<std::string> changed_; // names of the components the edit touched
};

class SceneRestoreCommand final : public core::Command {
public:
    SceneRestoreCommand(Scene& scene, std::string label, SceneSnapshot before, SceneSnapshot after)
        : scene_(&scene), label_(std::move(label)), before_(std::move(before)),
          after_(std::move(after)) {}

    [[nodiscard]] std::expected<void, core::Error> apply() override {
        restore_scene(*scene_, after_);
        return {};
    }
    [[nodiscard]] std::expected<void, core::Error> revert() override {
        restore_scene(*scene_, before_);
        return {};
    }
    [[nodiscard]] std::string_view label() const override { return label_; }
    // A snapshot copies every entity: a rough per-entity size (their
    // components live in a registry of their own), twice.
    [[nodiscard]] std::size_t bytes() const override {
        constexpr std::size_t per_entity = 512;
        return sizeof(*this) + label_.capacity() +
               (before_.entities.size() + after_.entities.size()) * per_entity;
    }

private:
    Scene*        scene_;
    std::string   label_;
    SceneSnapshot before_;
    SceneSnapshot after_;
};

// A rough size of a snapshot for the history's budget: a per-entity base, the
// Children lists it copied, and its links.
[[nodiscard]] std::size_t snapshot_bytes(const EntitySnapshot& s) {
    constexpr std::size_t per_entity = 512;
    std::size_t total = s.entities.size() * per_entity;
    for (const auto [e, kids] : s.components.view<const Children>().each()) {
        total += kids.entities.capacity() * sizeof(entt::entity);
    }
    for (const EntitySnapshot::Links& l : s.links) {
        total += sizeof(l) + (l.children ? l.children->entities.capacity() * sizeof(entt::entity) : 0);
    }
    return total;
}

// A structural edit that touched a few entities: just those, before and after.
class SubtreeEditCommand final : public core::Command {
public:
    SubtreeEditCommand(Scene& scene, std::string label, EntitySnapshot before, EntitySnapshot after,
                       std::vector<entt::entity> touched)
        : scene_(&scene), label_(std::move(label)), before_(std::move(before)),
          after_(std::move(after)), touched_(std::move(touched)) {}

    [[nodiscard]] std::expected<void, core::Error> apply() override {
        return restore_entities(*scene_, after_, touched_);
    }
    [[nodiscard]] std::expected<void, core::Error> revert() override {
        return restore_entities(*scene_, before_, touched_);
    }
    [[nodiscard]] std::string_view label() const override { return label_; }
    [[nodiscard]] std::size_t bytes() const override {
        return sizeof(*this) + label_.capacity() + touched_.capacity() * sizeof(entt::entity) +
               snapshot_bytes(before_) + snapshot_bytes(after_);
    }

private:
    Scene*                    scene_;
    std::string               label_;
    EntitySnapshot            before_;
    EntitySnapshot            after_;
    std::vector<entt::entity> touched_; // every entity either snapshot may hold
};

} // namespace

EntityValues capture_entity_values(const Scene& scene, entt::entity entity) {
    const entt::registry& r = scene.registry();
    EntityValues out;
    if (entity == entt::null || !r.valid(entity)) return out;
    out.exists = true;
    if (const auto* name = r.try_get<Name>(entity)) out.name = name->value;
    EncodeOptions options;
    options.transform_as_matrix = true; // exact: no rounding through position / rotation
    options.include_read_only = false;  // provenance cannot be applied back
    out.components = encode_components(r, entity, options);
    return out;
}

std::expected<void, core::Error> restore_entity_values(Scene& scene, entt::entity entity,
                                                       const EntityValues& values,
                                                       std::span<const std::string> only,
                                                       bool restore_components) {
    entt::registry& r = scene.registry();
    if (!values.exists) return fail("cannot restore an entity that did not exist");
    if (entity == entt::null || !r.valid(entity)) return fail("the entity no longer exists");
    if (auto* name = r.try_get<Name>(entity)) {
        name->value = values.name;
    } else {
        r.emplace<Name>(entity, values.name);
    }
    if (!restore_components) return {}; // a rename: the components stay as they are
    EncodeOptions options;
    options.transform_as_matrix = true;
    options.include_read_only = false;
    options.only = only;
    const nlohmann::json current = encode_components(r, entity, options);
    const ComponentRegistry& components = component_registry();
    for (std::size_t i = 0; i < components.size(); ++i) {
        const ComponentCodec& codec = components.at(i);
        if (!codec.writable) continue;
        if (!only.empty() && std::ranges::find(only, codec.name) == only.end()) continue;
        const auto want = values.components.find(codec.name);
        const auto have = current.find(codec.name);
        if (want != values.components.end()) {
            if (have != current.end() && *have == *want) continue; // already so
            if (auto ok = apply_component(r, entity, codec.name, *want, /*strict=*/false); !ok) {
                return fail("restoring " + codec.name + ": " + ok.error().message);
            }
        } else if (have != current.end() && codec.remove) {
            (void)remove_component(r, entity, codec.name);
        }
    }
    return {};
}

std::unique_ptr<core::Command> make_entity_edit(Scene& scene, entt::entity entity,
                                                std::string label, EntityValues before,
                                                EntityValues after, std::uint64_t merge_target) {
    return std::make_unique<EntityEditCommand>(scene, entity, std::move(label), std::move(before),
                                               std::move(after), merge_target);
}

std::unique_ptr<core::Command> make_scene_edit(Scene& scene, std::string label,
                                               SceneSnapshot before, SceneSnapshot after) {
    return std::make_unique<SceneRestoreCommand>(scene, std::move(label), std::move(before),
                                                 std::move(after));
}

std::unique_ptr<core::Command> make_subtree_edit(Scene& scene, std::string label,
                                                 EntitySnapshot before, EntitySnapshot after,
                                                 std::vector<entt::entity> touched) {
    return std::make_unique<SubtreeEditCommand>(scene, std::move(label), std::move(before),
                                                std::move(after), std::move(touched));
}

} // namespace engine::scene
