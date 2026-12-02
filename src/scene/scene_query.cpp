// scene query evaluation — see engine/scene/scene_query.hpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene_query.hpp"

namespace engine::scene {

namespace {

using Json = nlohmann::json;

// Component values are floats; a literal like 0.1 never equals its float
// widened to double, so numbers compare with float precision.
[[nodiscard]] bool numbers_equal(double a, double b) {
    if (a == b) return true;
    const double scale = std::max({1.0, std::abs(a), std::abs(b)});
    return std::abs(a - b) <= 1.0e-6 * scale;
}

[[nodiscard]] bool json_equal(const Json& a, const Json& b) {
    if (a.is_number() && b.is_number()) return numbers_equal(a.get<double>(), b.get<double>());
    if (a.is_array() && b.is_array()) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (!json_equal(a[i], b[i])) return false;
        }
        return true;
    }
    if (a.is_object() && b.is_object()) {
        if (a.size() != b.size()) return false;
        for (const auto& [key, item] : a.items()) {
            const auto it = b.find(key);
            if (it == b.end() || !json_equal(item, *it)) return false;
        }
        return true;
    }
    return a == b;
}

// Three-way order of two numbers or two strings; nullopt when they don't compare.
[[nodiscard]] std::optional<int> order(const Json& a, const Json& b) {
    if (a.is_number() && b.is_number()) {
        const double x = a.get<double>();
        const double y = b.get<double>();
        if (numbers_equal(x, y)) return 0;
        return x < y ? -1 : 1;
    }
    if (a.is_string() && b.is_string()) {
        const int c = a.get_ref<const std::string&>().compare(b.get_ref<const std::string&>());
        return c < 0 ? -1 : (c > 0 ? 1 : 0);
    }
    return std::nullopt;
}

[[nodiscard]] bool compare(QueryOp op, const Json& field, const Json& value) {
    switch (op) {
    case QueryOp::eq: return json_equal(field, value);
    case QueryOp::ne: return !json_equal(field, value);
    case QueryOp::lt:
    case QueryOp::le:
    case QueryOp::gt:
    case QueryOp::ge: {
        const auto c = order(field, value);
        if (!c) return false;
        if (op == QueryOp::lt) return *c < 0;
        if (op == QueryOp::le) return *c <= 0;
        if (op == QueryOp::gt) return *c > 0;
        return *c >= 0;
    }
    case QueryOp::in:
        return std::ranges::any_of(value, [&](const Json& v) { return json_equal(field, v); });
    case QueryOp::contains:
        if (field.is_string()) {
            return value.is_string() &&
                   field.get_ref<const std::string&>().find(value.get_ref<const std::string&>()) !=
                       std::string::npos;
        }
        if (field.is_array()) {
            return std::ranges::any_of(field, [&](const Json& v) { return json_equal(v, value); });
        }
        if (field.is_object()) return value.is_string() && field.contains(value.get_ref<const std::string&>());
        return false;
    case QueryOp::exists: return !field.is_null();
    }
    return false;
}

struct LeafStats {
    std::size_t with_component = 0; // entities the leaf saw carrying its component
    std::size_t with_field = 0;      // ...of which had the field
};

// Per-run evaluation state: each candidate's encoded components (encoded
// once however many predicates read them) and per-leaf statistics.
class Evaluator {
public:
    explicit Evaluator(const entt::registry& registry) : registry_(registry) {}

    void begin(entt::entity e) {
        entity_ = e;
        encoded_.clear();
    }

    [[nodiscard]] bool eval(const QueryPredicate& p) {
        switch (p.kind) {
        case QueryPredicate::Kind::all_of:
            return std::ranges::all_of(p.children, [&](const QueryPredicate& c) { return eval(c); });
        case QueryPredicate::Kind::any_of:
            return std::ranges::any_of(p.children, [&](const QueryPredicate& c) { return eval(c); });
        case QueryPredicate::Kind::negate: return !eval(p.children.front());
        case QueryPredicate::Kind::leaf: return eval_leaf(p);
        }
        return false;
    }

    [[nodiscard]] const std::unordered_map<const QueryPredicate*, LeafStats>& stats() const {
        return stats_;
    }

private:
    [[nodiscard]] bool eval_leaf(const QueryPredicate& p) {
        if (!p.codec->has(registry_, entity_)) return false;
        const Json& component = encoded(*p.codec);
        LeafStats& s = stats_[&p];
        ++s.with_component;
        const Json* field = resolve_field_path(component, p.path);
        if (field == nullptr) return false;
        ++s.with_field;
        return compare(p.op, *field, p.value);
    }

    [[nodiscard]] const Json& encoded(const ComponentCodec& codec) {
        for (const auto& [c, value] : encoded_) {
            if (c == &codec) return value;
        }
        encoded_.emplace_back(&codec, codec.encode(registry_, entity_, EncodeOptions{}));
        return encoded_.back().second;
    }

    const entt::registry& registry_;
    entt::entity          entity_ = entt::null;
    std::vector<std::pair<const ComponentCodec*, Json>>   encoded_;
    std::unordered_map<const QueryPredicate*, LeafStats> stats_;
};

// The candidates: the smallest pool among Transform's (every scene entity
// has one) and those of the components every match must carry.
[[nodiscard]] const entt::sparse_set* driving_pool(const entt::registry& registry, const Query& q) {
    const entt::sparse_set* best = registry.storage<Transform>();
    if (best == nullptr) return nullptr;
    const auto consider = [&](const ComponentCodec* codec) {
        if (!codec->storage) return;
        const entt::sparse_set* pool = codec->storage(registry);
        // No pool yet: no entity carries the component, so nothing matches.
        if (pool == nullptr || pool->size() < best->size()) best = pool;
    };
    for (const ComponentCodec* c : q.all) {
        if (best != nullptr) consider(c);
    }
    for (const QueryPredicate& p : q.where) {
        if (best != nullptr && p.kind == QueryPredicate::Kind::leaf) consider(p.codec);
    }
    return best;
}

[[nodiscard]] const std::string* name_ptr(const entt::registry& registry, entt::entity e) {
    const auto* n = registry.try_get<Name>(e);
    return n != nullptr ? &n->value : nullptr;
}

[[nodiscard]] bool passes_filters(const entt::registry& registry, const Query& q, entt::entity e) {
    if (!registry.all_of<Transform>(e)) return false;
    const auto has = [&](const ComponentCodec* c) { return c->has(registry, e); };
    if (!std::ranges::all_of(q.all, has)) return false;
    if (!q.any.empty() && !std::ranges::any_of(q.any, has)) return false;
    if (std::ranges::any_of(q.none, has)) return false;
    if (q.name || !q.name_contains.empty()) {
        const std::string* n = name_ptr(registry, e);
        const std::string_view value = n != nullptr ? std::string_view(*n) : std::string_view();
        if (q.name && value != *q.name) return false;
        if (!q.name_contains.empty() && value.find(q.name_contains) == std::string_view::npos) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool spatial(const Query& q, const glm::vec3& p, float& distance) {
    if (q.near_point) {
        distance = glm::length(p - *q.near_point);
        if (!(distance <= q.near_radius)) return false;
    }
    if (q.box_min && (glm::any(glm::lessThan(p, *q.box_min)) || glm::any(glm::greaterThan(p, *q.box_max)))) {
        return false;
    }
    return true;
}

[[nodiscard]] std::uint64_t id_of(entt::entity e) {
    return static_cast<std::uint64_t>(entt::to_integral(e));
}

void sort_hits(const entt::registry& registry, const Query& q, std::vector<QueryHit>& hits,
               std::size_t needed) {
    const auto by_id = [](const QueryHit& a, const QueryHit& b) { return id_of(a.entity) < id_of(b.entity); };
    const auto partial = [&](auto less) {
        needed = std::min(needed, hits.size());
        const auto mid = hits.begin() + static_cast<std::ptrdiff_t>(needed);
        std::partial_sort(hits.begin(), mid, hits.end(), less);
    };
    switch (q.sort) {
    case QuerySort::id: partial(by_id); return;
    case QuerySort::distance:
        partial([&](const QueryHit& a, const QueryHit& b) {
            return a.distance != b.distance ? a.distance < b.distance : by_id(a, b);
        });
        return;
    case QuerySort::name:
        partial([&](const QueryHit& a, const QueryHit& b) {
            const std::string* na = name_ptr(registry, a.entity);
            const std::string* nb = name_ptr(registry, b.entity);
            const std::string_view x = na != nullptr ? std::string_view(*na) : std::string_view();
            const std::string_view y = nb != nullptr ? std::string_view(*nb) : std::string_view();
            return x != y ? x < y : by_id(a, b);
        });
        return;
    }
}

void collect_warnings(const QueryPredicate& p, const Evaluator& ev, std::vector<std::string>& out) {
    if (p.kind != QueryPredicate::Kind::leaf) {
        for (const QueryPredicate& c : p.children) collect_warnings(c, ev, out);
        return;
    }
    const auto it = ev.stats().find(&p);
    if (it == ev.stats().end() || it->second.with_component == 0 || it->second.with_field > 0) return;
    out.push_back(p.location + ": no '" + p.component + "' component of the " +
                  std::to_string(it->second.with_component) + " examined has the field '" +
                  p.field + "' (scene.get shows a component's fields)");
}

} // namespace

glm::vec3 exact_world_position(const entt::registry& registry, entt::entity e) {
    glm::mat4 m(1.0F);
    std::size_t guard = 0;
    for (entt::entity a = e; a != entt::null && registry.valid(a) && guard < 100'000; ++guard) {
        if (const auto* t = registry.try_get<Transform>(a)) m = t->local * m;
        const auto* parent = registry.try_get<Parent>(a);
        a = parent != nullptr ? parent->entity : entt::entity{entt::null};
    }
    return glm::vec3(m[3]);
}

QueryResult run_query(const entt::registry& registry, const Query& q) {
    QueryResult result;
    const entt::sparse_set* pool = driving_pool(registry, q);
    if (pool == nullptr) return result;

    const bool needs_position = q.near_point.has_value() || q.box_min.has_value();
    Evaluator ev(registry);
    std::vector<QueryHit> hits;
    for (const entt::entity e : *pool) {
        // Pools with in-place deletion keep tombstones in their packed array.
        if (e == entt::tombstone || !registry.valid(e)) continue;
        ++result.scanned;
        if (!passes_filters(registry, q, e)) continue;
        QueryHit hit{.entity = e};
        if (needs_position) {
            hit.world_position = exact_world_position(registry, e);
            if (!spatial(q, hit.world_position, hit.distance)) continue;
        }
        if (!q.where.empty()) {
            ev.begin(e);
            if (!std::ranges::all_of(q.where, [&](const QueryPredicate& p) { return ev.eval(p); })) {
                continue;
            }
        }
        hits.push_back(hit);
    }
    for (const QueryPredicate& p : q.where) collect_warnings(p, ev, result.warnings);

    result.total = hits.size();
    if (q.offset >= hits.size()) return result;
    sort_hits(registry, q, hits, q.offset + q.limit);
    const std::size_t end = std::min(hits.size(), q.offset + q.limit);
    result.hits.assign(hits.begin() + static_cast<std::ptrdiff_t>(q.offset),
                       hits.begin() + static_cast<std::ptrdiff_t>(end));
    if (!needs_position) {
        for (QueryHit& h : result.hits) h.world_position = exact_world_position(registry, h.entity);
    }
    return result;
}

} // namespace engine::scene
