// debug.trace — one entity's timeline (ROADMAP A14.2, issue #330): its
// script output and errors (log lines tagged with the entity), its scene
// events (component changes, behaviour-tree status changes, script errors,
// creation and destruction) and its contacts and trigger overlaps, merged in
// the order they were recorded. Each source keeps its own cursor, so a
// caller polls the trace incrementally like debug.log and events.poll.

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/event_ring.hpp"
#include "engine/core/log.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr int k_max_entries = 2000;

// The sources a trace merges.
enum class Source : std::uint8_t { log, scene, physics };
constexpr std::array<std::string_view, 3> k_sources = {"log", "scene", "physics"};

struct Entry {
    double        time_s = 0.0; // on the log ring's clock
    Source        source = Source::log;
    std::uint64_t seq = 0;
    Json          body;
};

// The cursor of each source: `since` (an object) as events.poll / debug.log
// cursors, absent sources from the start.
struct Since {
    std::array<std::uint64_t, 3> seq{};
};

[[nodiscard]] std::expected<Since, RpcError> read_since(const Json* since) {
    Since out;
    if (since == nullptr || since->is_null()) return out;
    if (!since->is_object()) return bad_params("since: expected {log?, scene?, physics?} (the last reply's cursors)");
    core::JsonFields f(*since, "since");
    for (std::size_t i = 0; i < k_sources.size(); ++i) {
        f.integer(k_sources[i], out.seq[i], 0, std::numeric_limits<std::int64_t>::max());
    }
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    return out;
}

[[nodiscard]] std::expected<std::array<bool, 3>, RpcError> read_sources(const Json* list) {
    std::array<bool, 3> want{true, true, true};
    if (list == nullptr || list->is_null()) return want;
    if (!list->is_array() || list->empty()) {
        return bad_params("sources: expected a non-empty array of \"log\", \"scene\", \"physics\"");
    }
    want.fill(false);
    for (const Json& s : *list) {
        const auto it = std::ranges::find(k_sources, s.is_string() ? s.get_ref<const std::string&>() : "");
        if (it == k_sources.end()) {
            return bad_params("sources: unknown source " + s.dump(-1, ' ', false, Json::error_handler_t::replace) +
                              " (known: log, scene, physics)");
        }
        want[static_cast<std::size_t>(it - k_sources.begin())] = true;
    }
    return want;
}

// Events of `ring` after `since` that involve `entity`, as entries; the
// examined cursor goes to `cursor`.
void collect_events(const entt::registry& r, const core::EventRing& ring, std::uint64_t since,
                    std::uint32_t entity, Source source, std::vector<Entry>& out, std::uint64_t& cursor,
                    std::uint64_t& dropped) {
    const core::EventQueryResult q = ring.query(since, ring.capacity());
    cursor = q.cursor;
    dropped = q.dropped;
    for (const core::Event& e : q.events) {
        if (e.entity_a != entity && e.entity_b != entity) continue;
        out.push_back(Entry{e.log_time_s, source, e.seq, event_json(r, e)});
    }
}

RpcResult debug_trace(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    // Destroyed entities can still be traced by their integer id.
    const Json* ref = f.raw("entity");
    const Json* since_param = f.raw("since");
    const Json* sources_param = f.raw("sources");
    int max = 200;
    f.integer("max", max, 1, k_max_entries);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (ref == nullptr || ref->is_null()) return bad_params("entity: required (an id or a unique name)");
    std::uint32_t entity = core::Event::no_entity;
    if (ref->is_number_integer() && ref->get<std::int64_t>() >= 0 && ref->get<std::int64_t>() <= 0xFFFFFFFELL) {
        entity = static_cast<std::uint32_t>(ref->get<std::int64_t>());
    } else {
        auto e = resolve_entity(r, *ref, "entity");
        if (!e) return std::unexpected(e.error());
        entity = static_cast<std::uint32_t>(entt::to_integral(*e));
    }
    auto since = read_since(since_param);
    if (!since) return std::unexpected(since.error());
    auto want = read_sources(sources_param);
    if (!want) return std::unexpected(want.error());

    std::vector<Entry> entries;
    bool log_more = false; // the log query stopped at its own limit
    Json cursors = Json::object();
    Json dropped = Json::object();
    if ((*want)[0]) {
        if (ctx.services.log_ring == nullptr) return unavailable("the engine log ring");
        core::LogQuery q;
        q.since_seq = since->seq[0];
        q.entity = entity;
        q.limit = static_cast<std::size_t>(k_max_entries);
        const core::LogQueryResult lr = ctx.services.log_ring->query(q);
        for (const core::LogLine& l : lr.lines) {
            entries.push_back(Entry{l.time_s, Source::log, l.seq,
                                    Json{{"kind", "log"},
                                         {"level", std::string(core::to_string(l.level))},
                                         {"category", l.category},
                                         {"message", l.message}}});
        }
        cursors["log"] = lr.cursor;
        log_more = lr.more;
        dropped["log"] = lr.missed;
    }
    const std::array<std::pair<Source, const core::EventRing*>, 2> rings = {
        std::pair{Source::scene, ctx.services.scene_event_ring}, std::pair{Source::physics, ctx.services.event_ring}};
    for (const auto& [source, ring] : rings) {
        const auto i = static_cast<std::size_t>(source);
        if (!(*want)[i]) continue;
        if (ring == nullptr) return unavailable("the engine " + std::string(k_sources[i]) + " event ring");
        std::uint64_t cursor = 0;
        std::uint64_t lost = 0;
        collect_events(r, *ring, since->seq[i], entity, source, entries, cursor, lost);
        cursors[std::string(k_sources[i])] = cursor;
        dropped[std::string(k_sources[i])] = lost;
    }

    // One timeline: recording order across the sources, a source's own
    // order within it.
    std::ranges::stable_sort(entries, [](const Entry& a, const Entry& b) { return a.time_s < b.time_s; });
    const bool cut = entries.size() > static_cast<std::size_t>(max);
    const bool more = cut || log_more;
    if (cut) {
        // Keep the oldest `max`; each source's cursor stops at its last kept
        // entry, so the next call continues exactly there.
        entries.resize(static_cast<std::size_t>(max));
        std::array<std::uint64_t, 3> last = since->seq;
        for (const Entry& e : entries) {
            auto& l = last[static_cast<std::size_t>(e.source)];
            l = std::max(l, e.seq);
        }
        for (std::size_t i = 0; i < k_sources.size(); ++i) {
            if ((*want)[i]) cursors[std::string(k_sources[i])] = last[i];
        }
    }
    Json timeline = Json::array();
    for (Entry& e : entries) {
        Json row = std::move(e.body);
        row["source"] = std::string(k_sources[static_cast<std::size_t>(e.source)]);
        row["seq"] = e.seq;
        row["t"] = e.time_s;
        timeline.push_back(std::move(row));
    }
    Json out = {{"entity", entity}, {"timeline", std::move(timeline)}, {"cursors", std::move(cursors)},
                {"dropped", std::move(dropped)}, {"more", more}};
    const auto e = static_cast<entt::entity>(entity);
    if (r.valid(e)) {
        const auto* n = r.try_get<scene::Name>(e);
        out["name"] = n != nullptr ? n->value : std::string();
    } else {
        out["destroyed"] = true;
    }
    return out;
}

} // namespace

void register_debug_trace_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("debug.trace",
                      "One entity's timeline: {entity, since?:{log, scene, physics}, sources?, max?=200} "
                      "-> {entity, name?, destroyed?, timeline:[{source, seq, t, kind, ...}], cursors, "
                      "dropped, more}: its script output and errors, scene events (components, bt "
                      "status) and contacts, in recording order.",
                      [ctx](const Json& p) { return debug_trace(*ctx, p); });
}

} // namespace engine::remote::world
