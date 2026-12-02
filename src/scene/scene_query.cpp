// scene query evaluation — see engine/scene/scene_query.hpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>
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

// Integers (ids, counts, enum values) compare exactly; -1 / 0 / 1, or
// nullopt unless both sides are integers.
[[nodiscard]] std::optional<int> integer_order(const Json& a, const Json& b) {
    if (!a.is_number_integer() || !b.is_number_integer()) return std::nullopt;
    const auto three_way = [](auto x, auto y) { return x < y ? -1 : (y < x ? 1 : 0); };
    const bool ua = a.is_number_unsigned();
    const bool ub = b.is_number_unsigned();
    if (ua && ub) return three_way(a.get_ref<const Json::number_unsigned_t&>(), b.get_ref<const Json::number_unsigned_t&>());
    if (!ua && !ub) return three_way(a.get_ref<const Json::number_integer_t&>(), b.get_ref<const Json::number_integer_t&>());
    // One unsigned, one signed: a negative signed value is the smaller.
    if (ua) {
        const auto y = b.get_ref<const Json::number_integer_t&>();
        return y < 0 ? 1 : three_way(a.get_ref<const Json::number_unsigned_t&>(), static_cast<std::uint64_t>(y));
    }
    const auto x = a.get_ref<const Json::number_integer_t&>();
    return x < 0 ? -1 : three_way(static_cast<std::uint64_t>(x), b.get_ref<const Json::number_unsigned_t&>());
}

[[nodiscard]] double as_double(const Json& v) {
    if (v.is_number_float()) return v.get_ref<const Json::number_float_t&>();
    if (v.is_number_unsigned()) return static_cast<double>(v.get_ref<const Json::number_unsigned_t&>());
    return static_cast<double>(v.get_ref<const Json::number_integer_t&>());
}

// Three-way order of a field `a` and an operand `b`. An integer field (ids,
// counts) compares exactly with any operand; a float field compares with
// float precision (component values are floats: a literal like 0.1 never
// equals its float widened to double).
[[nodiscard]] int number_order(const Json& a, const Json& b) {
    if (const auto exact = integer_order(a, b)) return *exact;
    const double x = as_double(a);
    const double y = as_double(b);
    if (a.is_number_integer()) return x < y ? -1 : (y < x ? 1 : 0);
    const double scale = std::max({1.0, std::abs(x), std::abs(y)});
    if (std::abs(x - y) <= 1.0e-6 * scale) return 0;
    return x < y ? -1 : 1;
}

[[nodiscard]] bool json_equal(const Json& a, const Json& b) {
    if (a.is_number() && b.is_number()) return number_order(a, b) == 0;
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
    if (a.is_number() && b.is_number()) return number_order(a, b);
    if (a.is_string() && b.is_string()) {
        const int c = a.get_ref<const std::string&>().compare(b.get_ref<const std::string&>());
        return c < 0 ? -1 : (c > 0 ? 1 : 0);
    }
    return std::nullopt;
}

[[nodiscard]] const char* type_name(const Json& v) {
    if (v.is_number()) return "number";
    if (v.is_string()) return "string";
    if (v.is_boolean()) return "boolean";
    if (v.is_array()) return "array";
    if (v.is_object()) return "object";
    return "null";
}

[[nodiscard]] bool same_type(const Json& a, const Json& b) {
    return std::string_view(type_name(a)) == type_name(b);
}

// Why `field` cannot be compared with the operand by `op` (empty: it can).
// A null field never errors: it is an unset optional field and only fails
// to match. eq / ne against null ask exactly that.
[[nodiscard]] std::string mismatch(QueryOp op, const Json& field, const Json& value) {
    if (field.is_null()) return {};
    switch (op) {
    case QueryOp::eq:
    case QueryOp::ne:
        if (value.is_null() || same_type(field, value)) return {};
        return std::string("the field is a ") + type_name(field) + " but the value is a " + type_name(value);
    case QueryOp::lt:
    case QueryOp::le:
    case QueryOp::gt:
    case QueryOp::ge:
        if (!field.is_number() && !field.is_string()) {
            return std::string("the field is a ") + type_name(field) + "; lt / le / gt / ge compare numbers or strings";
        }
        if (same_type(field, value)) return {};
        return std::string("the field is a ") + type_name(field) + " but the value is a " + type_name(value);
    case QueryOp::in:
        if (std::ranges::any_of(value, [&](const Json& v) { return v.is_null() || same_type(field, v); })) return {};
        return std::string("the field is a ") + type_name(field) + " but no value in the list is";
    case QueryOp::contains:
        if (field.is_array()) return {};
        if (field.is_string() || field.is_object()) {
            if (value.is_string()) return {};
            return std::string("the field is a ") + type_name(field) + "; contains takes a string value for it, not a " +
                   type_name(value);
        }
        return std::string("the field is a ") + type_name(field) + "; contains needs a string, array or object field";
    case QueryOp::exists: return {};
    }
    return {};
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
    // The first type mismatch met, as an error message.
    [[nodiscard]] const std::optional<std::string>& error() const { return error_; }

private:
    [[nodiscard]] bool eval_leaf(const QueryPredicate& p) {
        if (!p.codec->has(registry_, entity_)) return false;
        const Json& component = encoded(*p.codec);
        LeafStats& s = stats_[&p];
        ++s.with_component;
        const Json* field = resolve_field_path(component, p.path);
        if (field == nullptr) return false;
        ++s.with_field;
        if (!error_) {
            if (std::string why = mismatch(p.op, *field, p.value); !why.empty()) {
                const auto* n = registry_.try_get<Name>(entity_);
                error_ = p.location + ": " + p.component + (p.field.empty() ? "" : "." + p.field) + " on '" +
                         (n != nullptr ? n->value : std::string()) + "' (id " +
                         std::to_string(entt::to_integral(entity_)) + "): " + why +
                         " (compare like with like; scene.get shows the field's value)";
            }
        }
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
    std::optional<std::string>                           error_;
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

// A hit's position in the sort order: its sort key, then its id.
struct SortKey {
    std::string_view name;
    float            distance = 0.0F;
    std::uint64_t    id = 0;
};

[[nodiscard]] SortKey key_of(const entt::registry& registry, const QueryHit& h) {
    const std::string* n = name_ptr(registry, h.entity);
    return SortKey{n != nullptr ? std::string_view(*n) : std::string_view(), h.distance, id_of(h.entity)};
}

[[nodiscard]] bool key_less(QuerySort sort, const SortKey& a, const SortKey& b) {
    switch (sort) {
    case QuerySort::id: return a.id < b.id;
    case QuerySort::distance: return a.distance != b.distance ? a.distance < b.distance : a.id < b.id;
    case QuerySort::name: return a.name != b.name ? a.name < b.name : a.id < b.id;
    }
    return a.id < b.id;
}

void sort_hits(const entt::registry& registry, const Query& q, std::vector<QueryHit>& hits,
               std::size_t needed) {
    needed = std::min(needed, hits.size());
    const auto mid = hits.begin() + static_cast<std::ptrdiff_t>(needed);
    std::partial_sort(hits.begin(), mid, hits.end(), [&](const QueryHit& a, const QueryHit& b) {
        return key_less(q.sort, key_of(registry, a), key_of(registry, b));
    });
}

[[nodiscard]] QueryCursor cursor_of(const entt::registry& registry, QuerySort sort, const QueryHit& h) {
    QueryCursor c{.sort = sort, .id = id_of(h.entity), .name = {}, .distance = 0.0F};
    if (sort == QuerySort::name) {
        if (const std::string* n = name_ptr(registry, h.entity)) c.name = *n;
    }
    if (sort == QuerySort::distance) c.distance = h.distance;
    return c;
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

std::string encode_query_cursor(const QueryCursor& c) {
    switch (c.sort) {
    case QuerySort::id: return "i:" + std::to_string(c.id);
    case QuerySort::name: return "n:" + std::to_string(c.id) + ":" + c.name;
    case QuerySort::distance: {
        // The float's exact bits: a decimal round trip could shift the key.
        std::uint32_t bits = 0;
        static_assert(sizeof(bits) == sizeof(c.distance));
        std::memcpy(&bits, &c.distance, sizeof(bits));
        char hex[9];
        for (int i = 7; i >= 0; --i, bits >>= 4U) hex[i] = "0123456789abcdef"[bits & 0xFU];
        hex[8] = '\0';
        return "d:" + std::to_string(c.id) + ":" + hex;
    }
    }
    return {};
}

std::expected<QueryResult, core::Error> run_query(const entt::registry& registry, const Query& q) {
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
            const bool match = std::ranges::all_of(q.where, [&](const QueryPredicate& p) { return ev.eval(p); });
            if (ev.error()) return std::unexpected(core::Error{*ev.error()});
            if (!match) continue;
        }
        hits.push_back(hit);
    }
    for (const QueryPredicate& p : q.where) collect_warnings(p, ev, result.warnings);

    result.total = hits.size();
    if (q.after) {
        const SortKey after{q.after->name, q.after->distance, q.after->id};
        std::erase_if(hits, [&](const QueryHit& h) { return !key_less(q.sort, after, key_of(registry, h)); });
    }
    if (q.offset >= hits.size()) return result;
    const std::size_t end = std::min(hits.size(), q.offset + q.limit);
    sort_hits(registry, q, hits, end);
    result.hits.assign(hits.begin() + static_cast<std::ptrdiff_t>(q.offset),
                       hits.begin() + static_cast<std::ptrdiff_t>(end));
    if (end < hits.size()) result.next = cursor_of(registry, q.sort, result.hits.back());
    if (!needs_position && q.positions) {
        for (QueryHit& h : result.hits) h.world_position = exact_world_position(registry, h.entity);
    }
    return result;
}

} // namespace engine::scene
