// edit.* — the undo history over the remote endpoint (ROADMAP E1.3): scene
// edits made through scene.* record into the same history as the editor's, and
// edit.undo / edit.redo / edit.history drive it, so a model can take back what
// it just did (and what the person did). No history (WorldServices::
// edit_history unset): the methods answer `unavailable`.
//
// Recording is a call filter around every synchronous method (the policy
// table below), not code inside each handler: a handler stays a plain edit.

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/scene/components.hpp"
#include "engine/scene/edit_history.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

// Largest scene a whole-scene step (clear, batch) records: it keeps two exact
// snapshots of the whole scene, so the cost is O(entities) per call. A step
// that names the entities it touches has no such limit.
constexpr std::size_t k_max_recorded_entities = 20'000;
constexpr int         k_max_steps = 100;

enum class Policy : std::uint8_t {
    none,       // reads, and edits the history does not track
    property,   // changes one entity (`entity`): a before / after of its values
    subtree,    // changes the entities affected_entities() names, and creates others
    structural, // changes the entity set or hierarchy widely: whole-scene snapshots
    batch,      // a scene.batch: one step, its inner calls record nothing
    terrain,    // edits the Terrain entity's component (no `entity` parameter)
};

struct Rule {
    std::string_view method;
    Policy           policy;
    std::string_view label;
};

// Add a method here only when everything it changes lives in the scene's
// entities and components (what the history can restore).
constexpr std::array<Rule, 10> k_rules = {{
    {"scene.update", Policy::property, ""}, // labelled from what changed (describe_edit)
    {"scene.remove_components", Policy::property, "Remove Components"},
    {"scene.create", Policy::subtree, "Create Entity"},
    {"scene.destroy", Policy::subtree, "Delete Entity"},
    {"scene.set_parent", Policy::subtree, "Re-parent"},
    {"scene.duplicate", Policy::subtree, "Duplicate"},
    {"scene.clear", Policy::structural, "Clear Scene"},
    {"asset.spawn_model", Policy::subtree, "Spawn Model"},
    {"terrain.set", Policy::terrain, "Edit Terrain"},
    {"scene.batch", Policy::batch, "Batch"},
}};

[[nodiscard]] const Rule* find_rule(std::string_view method) {
    const auto it = std::ranges::find(k_rules, method, &Rule::method);
    return it == k_rules.end() ? nullptr : &*it;
}

// What a subtree call may change besides the entities it creates: the ones it
// moves or destroys (`affected`, rebuilt on undo), and the parents whose
// Children list it edits (`linked`, relinked in place).
struct Touched {
    std::vector<entt::entity> affected;
    std::vector<entt::entity> linked;
};

// nullopt: a reference does not resolve (the handler reports it).
[[nodiscard]] std::optional<Touched>
affected_entities(std::string_view method, const entt::registry& r, const Json& params) {
    Touched out;
    const auto parent_param = [&]() -> std::optional<entt::entity> {
        const auto it = params.is_object() ? params.find("parent") : params.end();
        if (it == params.end()) return entt::entity{entt::null};
        auto p = resolve_parent(r, *it, "parent");
        if (!p) return std::nullopt;
        return *p;
    };
    if (method == "scene.create" || method == "asset.spawn_model") {
        // New entities, under `parent` when given.
        const auto p = parent_param();
        if (!p) return std::nullopt;
        out.linked.push_back(*p);
        return out;
    }
    const auto it = params.is_object() ? params.find("entity") : params.end();
    if (it == params.end()) return std::nullopt;
    auto e = resolve_entity(r, *it, "entity");
    if (!e) return std::nullopt;
    out.linked.push_back(parent_of(r, *e));
    if (method == "scene.destroy") {
        out.affected = subtree(r, *e);
    } else if (method == "scene.set_parent") {
        out.affected.push_back(*e);
        const auto p = parent_param();
        if (!p) return std::nullopt;
        out.linked.push_back(*p);
    } else if (method == "scene.duplicate") {
        const auto p = parent_param();
        if (!p) return std::nullopt;
        out.linked.push_back(*p);
    } else {
        return std::nullopt;
    }
    return out;
}

// Runs `next` as one step that touches `affected` (and what it creates), or,
// with no list, as a whole-scene step (the scene before and after).
RpcResult record_structural(Context& ctx, scene::EditHistory& history, std::string label,
                            const std::function<RpcResult()>& next, bool suppress_inner,
                            const Touched* touched = nullptr) {
    if (touched == nullptr &&
        ctx.scene->registry().storage<entt::entity>().size() > k_max_recorded_entities) {
        // Too big to snapshot: the edit happens, the history no longer matches.
        RpcResult r = next();
        if (r) history.reset();
        return r;
    }
    const scene::SceneChangeLog* log = scene::change_log(ctx.scene->registry());
    const std::uint64_t          changes_before = log != nullptr ? log->change_count() : 0;
    scene::PendingSceneEdit pending = touched != nullptr
                                          ? history.begin_scene_edit(*ctx.scene, touched->affected,
                                                                     touched->linked)
                                          : history.begin_scene_edit(*ctx.scene);
    RpcResult               result = suppress_inner ? [&] {
        scene::EditHistory::SuppressScope quiet(history);
        return next();
    }() : next();
    // Only a call that changed the scene is a step: a refused or rolled-back
    // batch (a success reply with applied: false) and a no-op (clearing an
    // empty scene) record nothing, and leave the redo branch alone.
    const bool changed = log == nullptr || log->change_count() != changes_before;
    history.end_scene_edit(pending, std::move(label), result.has_value() && changed,
                           /*editor_frame=*/false);
    return result;
}

RpcResult filtered(Context& ctx, const std::string& method, const Json& params,
                   const std::function<RpcResult()>& next) {
    scene::EditHistory* history = ctx.services.edit_history;
    const Rule*         rule = history != nullptr && history->recording() ? find_rule(method) : nullptr;
    if (rule == nullptr) return next();
    switch (rule->policy) {
    case Policy::subtree: {
        const auto touched = affected_entities(method, ctx.scene->registry(), params);
        if (!touched) return next(); // a bad reference: the handler reports it
        return record_structural(ctx, *history, std::string(rule->label), next, false, &*touched);
    }
    case Policy::structural:
        return record_structural(ctx, *history, std::string(rule->label), next, false);
    case Policy::terrain: {
        const auto terrain = ctx.scene->registry().view<scene::Terrain>();
        if (terrain.begin() == terrain.end()) return next();
        scene::PendingPropertyEdit pending =
            history->begin_property_edit(*ctx.scene, *terrain.begin(), true);
        RpcResult result = next();
        history->end_property_edit(pending, 0);
        return result;
    }
    case Policy::batch:
        return record_structural(ctx, *history, std::string(rule->label), next, true);
    case Policy::property: {
        const Json* ref = params.is_object() && params.contains("entity") ? &params["entity"] : nullptr;
        if (ref == nullptr) return next();
        auto e = resolve_entity(ctx.scene->registry(), *ref, "entity");
        if (!e) return next(); // the handler reports the bad reference
        scene::PendingPropertyEdit pending = history->begin_property_edit(*ctx.scene, *e, true);
        RpcResult                  result = next();
        history->end_property_edit(pending, 0);
        return result;
    }
    case Policy::none: break;
    }
    return next();
}

[[nodiscard]] Json state_json(const scene::EditHistory& h) {
    return Json{{"can_undo", h.can_undo()},     {"can_redo", h.can_redo()},
                {"undo_label", h.undo_label()}, {"redo_label", h.redo_label()},
                {"clean", h.is_clean()},        {"recording", h.recording()}};
}

[[nodiscard]] std::expected<scene::EditHistory*, RpcError> history_of(Context& ctx,
                                                                      std::string_view method) {
    if (ctx.services.edit_history == nullptr) {
        return rpc_fail(rpc_code::unavailable,
                        std::string(method) + ": the undo history is not available here");
    }
    return ctx.services.edit_history;
}

// {steps?=1} -> {done:[labels], can_undo, ...}. Undoes (or redoes) up to
// `steps` steps; fails when there is none to take.
RpcResult step_history(Context& ctx, const Json& params, bool undo) {
    const std::string method = undo ? "edit.undo" : "edit.redo";
    core::JsonFields f(params, "");
    int steps = 1;
    f.integer("steps", steps, 1, k_max_steps);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto history = history_of(ctx, method);
    if (!history) return std::unexpected(history.error());
    scene::EditHistory& h = **history;
    if (!h.recording()) {
        return rpc_fail(rpc_code::failed, method + ": the scene is playing; edits are not recorded "
                                                    "until Stop");
    }
    Json done = Json::array();
    for (int i = 0; i < steps; ++i) {
        if (undo ? !h.can_undo() : !h.can_redo()) break;
        std::string label = undo ? h.undo_label() : h.redo_label();
        auto r = undo ? h.undo(*ctx.scene) : h.redo(*ctx.scene);
        if (!r) {
            if (done.empty()) return rpc_fail(rpc_code::failed, method + ": " + r.error().message);
            break;
        }
        done.push_back(std::move(label));
    }
    if (done.empty()) {
        return rpc_fail(rpc_code::failed, undo ? "edit.undo: nothing to undo" : "edit.redo: nothing to redo");
    }
    Json out = state_json(h);
    out["done"] = std::move(done);
    return out;
}

// {limit?=50} -> state + {undo:[labels newest first], redo:[labels next first]}.
RpcResult history_get(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    int limit = 50;
    f.integer("limit", limit, 1, 1000);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto history = history_of(ctx, "edit.history");
    if (!history) return std::unexpected(history.error());
    const scene::EditHistory& h = **history;
    Json out = state_json(h);
    const auto entries = h.stack.history();
    const std::size_t undo_count = h.stack.undo_count();
    Json undo = Json::array();
    for (std::size_t i = undo_count; i > 0 && undo.size() < static_cast<std::size_t>(limit); --i) {
        undo.push_back(entries[i - 1].label);
    }
    Json redo = Json::array();
    for (std::size_t i = undo_count; i < entries.size() && redo.size() < static_cast<std::size_t>(limit); ++i) {
        redo.push_back(entries[i].label);
    }
    out["undo"] = std::move(undo);
    out["redo"] = std::move(redo);
    out["undo_count"] = undo_count;
    out["redo_count"] = h.stack.redo_count();
    out["bytes"] = h.stack.bytes();
    return out;
}

} // namespace

void register_edit_history_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("edit.undo",
                      "Undo the last edit (the person's or yours): {steps?=1} -> {done:[labels], "
                      "can_undo, can_redo, undo_label, redo_label, clean, recording}. Fails when "
                      "there is nothing to undo or the scene is playing.",
                      [ctx](const Json& p) { return step_history(*ctx, p, true); });
    server.add_method("edit.redo",
                      "Redo what edit.undo took back: {steps?=1} -> as edit.undo.",
                      [ctx](const Json& p) { return step_history(*ctx, p, false); });
    server.add_method("edit.history",
                      "The undo history: {limit?=50} -> {can_undo, can_redo, undo_label, "
                      "redo_label, clean, recording, undo:[labels, newest first], redo:[labels, "
                      "next first], undo_count, redo_count, bytes}.",
                      [ctx](const Json& p) { return history_get(*ctx, p); });
    if (ctx->services.edit_history != nullptr) {
        // The context outlives the server's calls; the server owns the filter.
        std::weak_ptr<Context> weak = ctx;
        server.set_call_filter([weak](const std::string& method, const Json& params,
                                      const std::function<RpcResult()>& next) -> RpcResult {
            const auto c = weak.lock();
            return c ? filtered(*c, method, params, next) : next();
        });
    }
}

} // namespace engine::remote::world
