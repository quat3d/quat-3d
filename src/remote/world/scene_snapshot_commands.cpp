// scene.snapshot / scene.snapshots / scene.diff — what changed in the world
// between two moments (ROADMAP A14.2, issue #328). A snapshot records every
// entity's components (the remote codec's JSON) in a bounded, expiring list
// that lives with the connection's server; a diff compares two snapshots, or
// one and the live scene ("now"). The records and the diff are in
// scene_diff.hpp.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/sim_clock.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"
#include "scene_diff.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_label = 64;
constexpr std::size_t k_max_filter = 256;
constexpr std::size_t k_max_components = 64;

// A non-negative integer that fits an id (clients send signed or unsigned).
[[nodiscard]] std::optional<std::uint32_t> as_id(const Json& v) {
    if (v.is_number_unsigned()) {
        const auto n = v.get<std::uint64_t>();
        return n <= 0xFFFFFFFFU ? std::optional<std::uint32_t>(static_cast<std::uint32_t>(n)) : std::nullopt;
    }
    if (v.is_number_integer()) {
        const auto n = v.get<std::int64_t>();
        return n >= 0 && n <= 0xFFFFFFFFLL ? std::optional<std::uint32_t>(static_cast<std::uint32_t>(n))
                                           : std::nullopt;
    }
    return std::nullopt;
}

struct State {
    SnapshotStore store;
};
using StatePtr = std::shared_ptr<State>;

[[nodiscard]] Json snapshot_json(SnapshotStore& store, const Snapshot& s) {
    Json out = {{"id", s.id},
                {"label", s.label},
                {"entities", s.world.entities.size()},
                {"bytes", s.world.bytes},
                {"expires_in_s", store.expires_in(s).count()}};
    if (s.frame) out["frame"] = *s.frame;
    if (s.sim_time_s) out["sim_time_s"] = *s.sim_time_s;
    return out;
}

[[nodiscard]] Snapshot take(const Context& ctx) {
    Snapshot s;
    s.world = record_world(ctx.scene->registry());
    if (ctx.services.frame_stats) s.frame = ctx.services.frame_stats().frame;
    if (ctx.services.sim_clock != nullptr) s.sim_time_s = ctx.services.sim_clock->state().sim_time_s;
    return s;
}

[[nodiscard]] std::string available(SnapshotStore& store) {
    std::string out;
    for (const Snapshot& s : store.all()) {
        if (store.find(s.id) == nullptr) continue; // expired since this request's prune
        out += (out.empty() ? "" : ", ") + std::to_string(s.id);
        if (!s.label.empty()) out += " '" + s.label + "'";
    }
    return out.empty() ? "none: take one with scene.snapshot" : out;
}

RpcResult snapshot(Context& ctx, State& st, const Json& params) {
    st.store.prune();
    core::JsonFields f(params, "");
    Snapshot s;
    f.string("label", s.label, k_max_label);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (s.label == "now") return bad_params("label: 'now' names the live scene in scene.diff");
    const std::string label = s.label;
    Snapshot taken = take(ctx);
    taken.label = label;
    std::uint32_t id = 0;
    auto evicted = st.store.add(std::move(taken), id);
    if (!evicted) return rpc_fail(rpc_code::failed, evicted.error());
    Json out = snapshot_json(st.store, *st.store.find(id));
    out["evicted"] = *evicted;
    return out;
}

RpcResult snapshots(State& st, const Json& params) {
    st.store.prune();
    core::JsonFields f(params, "");
    const Json* drop = f.raw("delete");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (drop != nullptr && !drop->is_null()) {
        if (drop->is_string() && drop->get_ref<const std::string&>() == "all") {
            st.store.clear();
        } else if (const auto id = as_id(*drop)) {
            if (!st.store.erase(*id)) {
                return bad_params("delete: no snapshot " + drop->dump() + " (live: " + available(st.store) + ")");
            }
        } else {
            return bad_params("delete: expected a snapshot id or \"all\"");
        }
    }
    Json list = Json::array();
    for (const Snapshot& s : st.store.all()) {
        if (st.store.find(s.id) != nullptr) list.push_back(snapshot_json(st.store, s));
    }
    const SnapshotLimits& l = st.store.limits();
    return Json{{"snapshots", std::move(list)},
                {"bytes", st.store.bytes()},
                {"limits", {{"count", l.max_count}, {"bytes", l.max_bytes}, {"ttl_s", l.ttl.count()}}}};
}

// A diff side: a snapshot id, a snapshot label (its newest), or "now".
struct Side {
    const Snapshot* snapshot = nullptr; // null: the live scene
    Json            info;
};

[[nodiscard]] std::expected<Side, RpcError> side(SnapshotStore& store, const Json* ref, const char* key) {
    if (ref == nullptr || ref->is_null()) return bad_params(std::string(key) + ": required (a snapshot id, label or \"now\")");
    Side out;
    if (ref->is_string() && ref->get_ref<const std::string&>() == "now") {
        out.info = "now";
        return out;
    }
    if (const auto id = as_id(*ref)) {
        out.snapshot = store.find(*id);
    } else if (ref->is_string() && !ref->get_ref<const std::string&>().empty()) {
        out.snapshot = store.find(ref->get_ref<const std::string&>());
    } else {
        return bad_params(std::string(key) + ": expected a snapshot id, label or \"now\"");
    }
    if (out.snapshot == nullptr) {
        return bad_params(std::string(key) + ": no snapshot " + ref->dump() +
                          " (expired or never taken; live: " + available(store) + ")");
    }
    out.info = snapshot_json(store, *out.snapshot);
    return out;
}

[[nodiscard]] std::expected<std::vector<std::string>, RpcError> component_filter(const Json* names) {
    std::vector<std::string> out;
    if (names == nullptr || names->is_null()) return out;
    if (!names->is_array() || names->empty()) {
        return bad_params("components: expected a non-empty array of component names");
    }
    if (names->size() > k_max_components) {
        return bad_params("components: at most " + std::to_string(k_max_components) + " names (got " +
                          std::to_string(names->size()) + ")");
    }
    for (const Json& n : *names) {
        if (!n.is_string() || scene::find_component_info(n.get_ref<const std::string&>()) == nullptr) {
            std::string known;
            for (const auto& c : scene::component_infos()) known += (known.empty() ? "" : ", ") + std::string(c.name);
            return bad_params("components: unknown component " +
                              n.dump(-1, ' ', false, Json::error_handler_t::replace) + " (known: " + known + ")");
        }
        out.push_back(n.get<std::string>());
    }
    return out;
}

// Integer ids are taken as given (an entity may exist on one side only);
// names resolve against the live scene.
[[nodiscard]] std::expected<std::optional<std::unordered_set<std::uint32_t>>, RpcError>
entity_filter(const entt::registry& r, const Json* refs) {
    if (refs == nullptr || refs->is_null()) return std::nullopt;
    if (!refs->is_array() || refs->empty() || refs->size() > k_max_filter) {
        return bad_params("entities: expected a non-empty array of at most " + std::to_string(k_max_filter) +
                          " entity ids or names");
    }
    std::unordered_set<std::uint32_t> out;
    for (std::size_t i = 0; i < refs->size(); ++i) {
        const Json& ref = (*refs)[i];
        if (const auto id = as_id(ref)) {
            out.insert(*id);
            continue;
        }
        auto e = resolve_entity(r, ref, "entities[" + std::to_string(i) + "]");
        if (!e) return std::unexpected(e.error());
        out.insert(entt::to_integral(*e));
    }
    return out;
}

RpcResult diff(Context& ctx, State& st, const Json& params) {
    // The only prune of the request: `a` and `b` below point into the store,
    // and a lookup that freed expired snapshots could free the other side.
    st.store.prune();
    core::JsonFields f(params, "");
    const Json* a_ref = f.raw("a");
    const Json* b_ref = f.raw("b");
    const Json* entities = f.raw("entities");
    const Json* components = f.raw("components");
    DiffOptions options;
    f.number("epsilon", options.epsilon, 0.0, 1.0e6).integer("max_changes", options.max_changes, 1, 5000);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    const Json now = "now";
    auto a = side(st.store, a_ref, "a");
    if (!a) return std::unexpected(a.error());
    auto b = side(st.store, b_ref != nullptr && !b_ref->is_null() ? b_ref : &now, "b");
    if (!b) return std::unexpected(b.error());
    auto comps = component_filter(components);
    if (!comps) return std::unexpected(comps.error());
    options.components = std::move(*comps);
    auto ents = entity_filter(ctx.scene->registry(), entities);
    if (!ents) return std::unexpected(ents.error());
    options.entities = std::move(*ents);

    WorldRecord live;
    if (a->snapshot == nullptr || b->snapshot == nullptr) live = record_world(ctx.scene->registry());
    const WorldRecord& wa = a->snapshot != nullptr ? a->snapshot->world : live;
    const WorldRecord& wb = b->snapshot != nullptr ? b->snapshot->world : live;
    Json out = diff_worlds(wa, wb, options);
    out["a"] = std::move(a->info);
    out["b"] = std::move(b->info);
    return out;
}

} // namespace

void register_scene_snapshot_commands(RpcServer& server, const ContextPtr& ctx) {
    auto st = std::make_shared<State>();
    server.add_method("scene.snapshot",
                      "Record the world for scene.diff: {label?} -> {id, label, entities, bytes, frame?, "
                      "sim_time_s?, expires_in_s, evicted}. Bounded (16, 256 MiB) and expiring (30 min).",
                      [ctx, st](const Json& p) { return snapshot(*ctx, *st, p); });
    server.add_method("scene.snapshots",
                      "The live snapshots: {delete?: id | \"all\"} -> {snapshots:[...], bytes, limits}.",
                      [st](const Json& p) { return snapshots(*st, p); });
    server.add_method("scene.diff",
                      "What changed between two snapshots, or one and the live scene: {a, b?=\"now\", "
                      "entities?, components?, epsilon?=0, max_changes?=500} -> {a, b, added, removed, "
                      "changed:[{entity, name, components:[{component, op, path, old?, new?, length?}]}], "
                      "counts, truncated}. Detail stops at max_changes or ~256 KiB; values over 4 KiB are "
                      "elided.",
                      [ctx, st](const Json& p) { return diff(*ctx, *st, p); });
}

} // namespace engine::remote::world
