// ComponentRegistry — see include/engine/scene/component_registry.hpp.

#include "engine/scene/component_registry.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "engine/core/log.hpp"

namespace engine::scene {

namespace {

[[nodiscard]] bool valid_component_name(std::string_view name) {
    if (name.empty() || name.size() > 64 || name[0] < 'a' || name[0] > 'z') return false;
    return std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

} // namespace

ComponentRegistry::ComponentRegistry() = default;
ComponentRegistry::~ComponentRegistry() = default;

std::expected<void, core::Error> ComponentRegistry::add(ComponentCodec codec) {
    const auto fail = [&](std::string why) {
        return std::unexpected(core::Error{"component '" + codec.name + "': " + std::move(why)});
    };
    if (!valid_component_name(codec.name)) {
        return fail("a component name is 1-64 lowercase letters, digits and '_', starting "
                    "with a letter");
    }
    if (find(codec.name) != nullptr) return fail("already registered");
    if (!codec.has || !codec.encode) return fail("a codec needs `has` and `encode`");
    if (codec.writable && !codec.apply) return fail("a writable codec needs `apply`");
    if (!codec.snapshot || !codec.duplicate) {
        return fail("a codec needs `snapshot` and `duplicate` (typed_codec<T> or add_copy_hooks<T> "
                    "fills them), or Play/Stop and Duplicate would drop the component");
    }
    if (!codec.copy_entity) {
        return fail("a codec needs `copy_entity` (typed_codec<T> or add_copy_hooks<T> fills it), "
                    "or undoing a structural edit would drop the component");
    }
    if (!codec.writable && codec.addable) return fail("a read-only component cannot be addable");
    // `after` constraints, checked against what is already registered in
    // both directions, so the registration order does not matter.
    for (const std::string& dep : codec.after) {
        if (dep == codec.name) return fail("lists itself in `after`");
        if (const ComponentCodec* d = find(dep); d != nullptr && d->order >= codec.order) {
            return fail("order " + std::to_string(codec.order) + " must be greater than '" + dep +
                        "' (" + std::to_string(d->order) + "), which it lists in `after`");
        }
    }
    for (const auto& c : codecs_) {
        if (std::ranges::find(c->after, codec.name) != c->after.end() && c->order <= codec.order) {
            return fail("order " + std::to_string(codec.order) + " must be less than '" + c->name +
                        "' (" + std::to_string(c->order) + "), which lists it in `after`");
        }
    }
    // Stable: equal orders keep registration order.
    const auto at = std::ranges::upper_bound(codecs_, codec.order, {},
                                             [](const auto& c) { return c->order; });
    codecs_.insert(at, std::make_unique<ComponentCodec>(std::move(codec)));
    rebuild_infos();
    return {};
}

bool ComponentRegistry::remove(std::string_view name) {
    const auto it = std::ranges::find_if(codecs_, [&](const auto& c) { return c->name == name; });
    if (it == codecs_.end()) return false;
    codecs_.erase(it);
    rebuild_infos();
    return true;
}

const ComponentCodec* ComponentRegistry::find(std::string_view name) const {
    for (const auto& c : codecs_) {
        if (c->name == name) return c.get();
    }
    return nullptr;
}

const ComponentCodec& ComponentRegistry::at(std::size_t index) const { return *codecs_[index]; }

void ComponentRegistry::rebuild_infos() {
    infos_.clear();
    infos_.reserve(codecs_.size());
    for (const auto& c : codecs_) infos_.push_back({c->name, c->summary, c->addable, c->writable});
}

ComponentRegistry& component_registry() {
    static ComponentRegistry registry;
    static const bool registered = [] {
        if (auto ok = register_engine_components(registry); !ok) {
            // A broken engine codec is a build defect (the EngineComponents
            // tests catch it): report it, keep what did register.
            core::log(core::LogLevel::error, "scene", "component registry: {}", ok.error().message);
        }
        return true;
    }();
    (void)registered;
    return registry;
}

} // namespace engine::scene
