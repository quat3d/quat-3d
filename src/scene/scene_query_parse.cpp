// scene query spec parsing and validation — see engine/scene/scene_query.hpp.

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/scene_query.hpp"

namespace engine::scene {

namespace {

using Json = nlohmann::json;

constexpr std::size_t k_max_name = 256;
constexpr std::size_t k_max_segment = 64;
constexpr std::size_t k_max_string_operand = 1024;

struct OpName {
    std::string_view name;
    QueryOp          op;
};
constexpr std::array<OpName, 9> k_ops = {{{"eq", QueryOp::eq},
                                          {"ne", QueryOp::ne},
                                          {"lt", QueryOp::lt},
                                          {"le", QueryOp::le},
                                          {"gt", QueryOp::gt},
                                          {"ge", QueryOp::ge},
                                          {"in", QueryOp::in},
                                          {"contains", QueryOp::contains},
                                          {"exists", QueryOp::exists}}};

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) {
    return std::unexpected(core::Error{std::move(message)});
}

[[nodiscard]] std::string known_components(const ComponentRegistry& registry) {
    std::string known;
    for (const ComponentInfo& info : registry.infos()) {
        known += (known.empty() ? "" : ", ") + std::string(info.name);
    }
    return known;
}

[[nodiscard]] std::expected<const ComponentCodec*, core::Error>
find_codec(const ComponentRegistry& registry, const Json& name, const std::string& where) {
    if (!name.is_string()) return fail(where + ": expected a component name (a string)");
    const auto& s = name.get_ref<const std::string&>();
    const ComponentCodec* codec = registry.find(s);
    if (codec == nullptr) {
        return fail(where + ": unknown component '" + s.substr(0, k_max_name) +
                    "' (known: " + known_components(registry) + ")");
    }
    return codec;
}

[[nodiscard]] std::expected<std::vector<const ComponentCodec*>, core::Error>
component_list(const ComponentRegistry& registry, const Json* list, const std::string& key,
               std::size_t max) {
    std::vector<const ComponentCodec*> out;
    if (list == nullptr || list->is_null()) return out;
    if (!list->is_array()) return fail(key + ": expected an array of component names");
    if (list->size() > max) {
        return fail(key + ": at most " + std::to_string(max) + " components");
    }
    for (std::size_t i = 0; i < list->size(); ++i) {
        auto codec = find_codec(registry, (*list)[i], key + "[" + std::to_string(i) + "]");
        if (!codec) return std::unexpected(codec.error());
        if (std::ranges::find(out, *codec) == out.end()) out.push_back(*codec);
    }
    return out;
}

// Whether `v` is a finite number (integers always are).
[[nodiscard]] bool finite_number(const Json& v) {
    return v.is_number() && (!v.is_number_float() || std::isfinite(v.get_ref<const Json::number_float_t&>()));
}

// A finite number or a string: what lt / le / gt / ge compare.
[[nodiscard]] bool orderable(const Json& v) { return finite_number(v) || v.is_string(); }

// Rejects operands that cannot be compared or would be expensive to.
[[nodiscard]] std::expected<void, core::Error> check_operand(const Json& v, const std::string& where,
                                                             std::size_t depth) {
    if (depth > 8) return fail(where + ": the value is nested too deeply (at most 8 levels)");
    if (v.is_number() && !finite_number(v)) {
        return fail(where + ": expected a finite number");
    }
    if (v.is_string() && v.get_ref<const std::string&>().size() > k_max_string_operand) {
        return fail(where + ": strings are at most " + std::to_string(k_max_string_operand) +
                    " bytes");
    }
    if (v.is_array() || v.is_object()) {
        if (v.size() > 256) return fail(where + ": at most 256 elements");
        for (const Json& item : v) {
            if (auto ok = check_operand(item, where, depth + 1); !ok) return ok;
        }
    }
    return {};
}

class PredicateParser {
public:
    PredicateParser(const ComponentRegistry& registry, const QueryLimits& limits)
        : registry_(registry), limits_(limits) {}

    [[nodiscard]] std::expected<QueryPredicate, core::Error> parse(const Json& node,
                                                                   const std::string& where,
                                                                   std::size_t depth) {
        if (++nodes_ > limits_.max_nodes) {
            return fail(where + ": too many predicates (at most " +
                        std::to_string(limits_.max_nodes) + " nodes in `where`)");
        }
        if (depth > limits_.max_depth) {
            return fail(where + ": predicates nest too deeply (at most " +
                        std::to_string(limits_.max_depth) + " levels of and / or / not)");
        }
        if (!node.is_object()) {
            return fail(where + ": expected a predicate object: {component, field?, op, value?}, "
                                "{and:[..]}, {or:[..]} or {not:{..}}");
        }
        for (const char* key : {"and", "or"}) {
            if (node.contains(key)) return parse_group(node, key, where, depth);
        }
        if (node.contains("not")) return parse_not(node, where, depth);
        return parse_leaf(node, where);
    }

private:
    [[nodiscard]] std::expected<QueryPredicate, core::Error>
    parse_group(const Json& node, const char* key, const std::string& where, std::size_t depth) {
        if (node.size() != 1) {
            return fail(where + ": '" + key + "' takes no other keys alongside it");
        }
        const Json& list = node.at(key);
        if (!list.is_array() || list.empty()) {
            return fail(where + "." + key + ": expected a non-empty array of predicates");
        }
        QueryPredicate p;
        p.kind = std::string_view(key) == "and" ? QueryPredicate::Kind::all_of
                                                : QueryPredicate::Kind::any_of;
        p.location = where;
        for (std::size_t i = 0; i < list.size(); ++i) {
            auto child = parse(list[i], where + "." + key + "[" + std::to_string(i) + "]", depth + 1);
            if (!child) return child;
            p.children.push_back(std::move(*child));
        }
        return p;
    }

    [[nodiscard]] std::expected<QueryPredicate, core::Error>
    parse_not(const Json& node, const std::string& where, std::size_t depth) {
        if (node.size() != 1) return fail(where + ": 'not' takes no other keys alongside it");
        auto child = parse(node.at("not"), where + ".not", depth + 1);
        if (!child) return child;
        QueryPredicate p;
        p.kind = QueryPredicate::Kind::negate;
        p.location = where;
        p.children.push_back(std::move(*child));
        return p;
    }

    [[nodiscard]] std::expected<QueryPredicate, core::Error> parse_leaf(const Json& node,
                                                                        const std::string& where) {
        QueryPredicate p;
        p.location = where;
        core::JsonFields f(node, where);
        f.known({"component", "field", "op", "value"});
        std::string op_name;
        f.string("field", p.field, 512).string("op", op_name, 16);
        const Json* component = f.raw("component");
        const Json* value = f.raw("value");
        if (auto ok = f.finish(); !ok) {
            return fail(ok.error().message +
                        " (a predicate is {component, field?, op, value?}, {and:[..]}, "
                        "{or:[..]} or {not:{..}})");
        }
        if (component == nullptr) return fail(where + ".component: required");
        auto codec = find_codec(registry_, *component, where + ".component");
        if (!codec) return std::unexpected(codec.error());
        p.codec = *codec;
        p.component = (*codec)->name;

        if (op_name.empty()) {
            return fail(where + ".op: required (one of eq, ne, lt, le, gt, ge, in, contains, exists)");
        }
        const auto it = std::ranges::find(k_ops, op_name, &OpName::name);
        if (it == k_ops.end()) {
            return fail(where + ".op: unknown operator '" + op_name +
                        "' (known: eq, ne, lt, le, gt, ge, in, contains, exists)");
        }
        p.op = it->op;

        auto path = parse_field_path(p.field, where + ".field", limits_.max_path_segments);
        if (!path) return std::unexpected(path.error());
        p.path = std::move(*path);

        const std::string value_where = where + ".value";
        if (p.op == QueryOp::exists) {
            if (value != nullptr) return fail(value_where + ": 'exists' takes no value");
            return p;
        }
        if (value == nullptr) return fail(value_where + ": required for '" + op_name + "'");
        if (auto ok = check_operand(*value, value_where, 0); !ok) return std::unexpected(ok.error());
        switch (p.op) {
        case QueryOp::lt:
        case QueryOp::le:
        case QueryOp::gt:
        case QueryOp::ge:
            if (!orderable(*value)) {
                return fail(value_where + ": '" + op_name + "' compares numbers or strings");
            }
            break;
        case QueryOp::in:
            if (!value->is_array() || value->empty() || value->size() > limits_.max_in_values) {
                return fail(value_where + ": 'in' takes a non-empty array of at most " +
                            std::to_string(limits_.max_in_values) + " values");
            }
            break;
        case QueryOp::contains:
            if (value->is_null()) return fail(value_where + ": 'contains' takes a non-null value");
            break;
        default: break;
        }
        p.value = *value;
        return p;
    }

    const ComponentRegistry& registry_;
    const QueryLimits&       limits_;
    std::size_t              nodes_ = 0;
};

[[nodiscard]] std::expected<void, core::Error> parse_spatial(const Json* near, const Json* box,
                                                             Query& q) {
    if (near != nullptr && !near->is_null()) {
        core::JsonFields f(*near, "near");
        if (!f.has("point")) f.fail("point", "required ([x, y, z], world space)");
        if (!f.has("radius")) f.fail("radius", "required (metres, >= 0)");
        glm::vec3 p(0.0F);
        float radius = 0.0F;
        f.vec3("point", p).number("radius", radius, 0.0F, 1.0e9F);
        if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
        q.near_point = p;
        q.near_radius = radius;
    }
    if (box != nullptr && !box->is_null()) {
        core::JsonFields f(*box, "box");
        if (!f.has("min")) f.fail("min", "required ([x, y, z])");
        if (!f.has("max")) f.fail("max", "required ([x, y, z])");
        glm::vec3 a(0.0F);
        glm::vec3 b(0.0F);
        f.vec3("min", a).vec3("max", b);
        if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
        if (glm::any(glm::greaterThan(a, b))) {
            return fail("box: min must be <= max on every axis");
        }
        q.box_min = a;
        q.box_max = b;
    }
    return {};
}

// Reads a `cursor` string back (encode_query_cursor's format).
[[nodiscard]] std::expected<QueryCursor, core::Error> parse_cursor(std::string_view text, QuerySort sort) {
    const auto bad = [] {
        return fail("cursor: not a cursor this query returned (pass a page's `next_cursor` unchanged, with the "
                    "same sort)");
    };
    if (text.size() < 3 || text[1] != ':') return bad();
    const char tag = text[0];
    const QuerySort want = tag == 'i' ? QuerySort::id : tag == 'n' ? QuerySort::name : QuerySort::distance;
    if ((tag != 'i' && tag != 'n' && tag != 'd') || want != sort) return bad();
    std::string_view rest = text.substr(2);
    QueryCursor c{.sort = sort, .id = 0, .name = {}, .distance = 0.0F};
    const std::size_t colon = rest.find(':');
    const std::string_view id = sort == QuerySort::id ? rest : rest.substr(0, colon);
    if (sort != QuerySort::id && colon == std::string_view::npos) return bad();
    const auto [end, ec] = std::from_chars(id.data(), id.data() + id.size(), c.id);
    if (ec != std::errc() || end != id.data() + id.size()) return bad();
    if (sort == QuerySort::name) c.name = std::string(rest.substr(colon + 1));
    if (sort == QuerySort::distance) {
        const std::string_view hex = rest.substr(colon + 1);
        std::uint32_t bits = 0;
        const auto [hend, hec] = std::from_chars(hex.data(), hex.data() + hex.size(), bits, 16);
        if (hex.size() != 8 || hec != std::errc() || hend != hex.data() + hex.size()) return bad();
        std::memcpy(&c.distance, &bits, sizeof(bits));
    }
    return c;
}

} // namespace

std::expected<std::vector<std::string>, core::Error>
parse_field_path(const std::string& field, std::string_view where, std::size_t max_segments) {
    std::vector<std::string> path;
    if (field.empty()) return path;
    std::size_t start = 0;
    while (start <= field.size()) {
        const std::size_t dot = std::min(field.find('.', start), field.size());
        const std::string_view segment(field.data() + start, dot - start);
        if (segment.empty() || segment.size() > k_max_segment) {
            return fail(std::string(where) + ": '" + field.substr(0, k_max_name) +
                        "' is not a dotted path of non-empty keys (e.g. \"position.y\")");
        }
        path.emplace_back(segment);
        if (path.size() > max_segments) {
            return fail(std::string(where) + ": at most " + std::to_string(max_segments) +
                        " path segments");
        }
        start = dot + 1;
    }
    return path;
}

const nlohmann::json* resolve_field_path(const nlohmann::json& value,
                                         const std::vector<std::string>& path) {
    const Json* node = &value;
    for (const std::string& segment : path) {
        if (node->is_object()) {
            const auto it = node->find(segment);
            if (it == node->end()) return nullptr;
            node = &*it;
            continue;
        }
        if (!node->is_array()) return nullptr;
        std::size_t index = 0;
        if (segment.size() == 1 && segment[0] >= 'w' && segment[0] <= 'z') {
            index = segment[0] == 'w' ? 3U : static_cast<std::size_t>(segment[0] - 'x');
        } else {
            const auto [end, ec] = std::from_chars(segment.data(), segment.data() + segment.size(), index);
            if (ec != std::errc() || end != segment.data() + segment.size()) return nullptr;
        }
        if (index >= node->size()) return nullptr;
        node = &(*node)[index];
    }
    return node;
}

std::expected<Query, core::Error> parse_query(const nlohmann::json& spec,
                                              const ComponentRegistry& registry,
                                              const QueryLimits& limits,
                                              const std::vector<std::string>& extra_keys) {
    Query q;
    q.limit = limits.default_limit;
    if (spec.is_null()) return q; // no filters: every entity
    if (!spec.is_object()) {
        return fail("expected a query object ({all?, any?, none?, name?, name_contains?, where?, "
                    "near?, box?, sort?, offset?, limit?})");
    }
    core::JsonFields f(spec, "");
    f.known({"all", "any", "none", "name", "name_contains", "where", "near", "box", "sort", "cursor",
             "offset", "limit"});
    for (const std::string& key : extra_keys) {
        f.known({std::string_view(key)});
        (void)f.raw(key);
    }
    const Json* all = f.raw("all");
    const Json* any = f.raw("any");
    const Json* none = f.raw("none");
    const Json* where = f.raw("where");
    const Json* near = f.raw("near");
    const Json* box = f.raw("box");
    if (f.has("name")) {
        std::string exact;
        f.string("name", exact, k_max_name);
        q.name = std::move(exact);
    }
    std::string cursor;
    f.string("cursor", cursor, k_max_name + 64);
    f.string("name_contains", q.name_contains, k_max_name);
    static constexpr std::array<core::EnumName<QuerySort>, 3> k_sorts = {
        {{"id", QuerySort::id}, {"name", QuerySort::name}, {"distance", QuerySort::distance}}};
    f.enumeration("sort", q.sort, std::span<const core::EnumName<QuerySort>>(k_sorts));
    f.integer("offset", q.offset, 0, 100'000'000);
    f.integer("limit", q.limit, 1, static_cast<std::int64_t>(limits.max_limit));
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    if (!cursor.empty()) {
        if (q.offset != 0) return fail("cursor: page with `cursor` or with `offset`, not both");
        auto after = parse_cursor(cursor, q.sort);
        if (!after) return std::unexpected(after.error());
        q.after = std::move(*after);
    }

    auto a = component_list(registry, all, "all", limits.max_components);
    if (!a) return std::unexpected(a.error());
    auto y = component_list(registry, any, "any", limits.max_components);
    if (!y) return std::unexpected(y.error());
    auto n = component_list(registry, none, "none", limits.max_components);
    if (!n) return std::unexpected(n.error());
    q.all = std::move(*a);
    q.any = std::move(*y);
    q.none = std::move(*n);
    for (const ComponentCodec* c : q.all) {
        if (std::ranges::find(q.none, c) != q.none.end()) {
            return fail("none: '" + c->name + "' is also in `all`, so nothing can match");
        }
    }

    if (where != nullptr && !where->is_null()) {
        if (!where->is_array()) {
            return fail("where: expected an array of predicates (all must hold)");
        }
        PredicateParser parser(registry, limits);
        for (std::size_t i = 0; i < where->size(); ++i) {
            auto p = parser.parse((*where)[i], "where[" + std::to_string(i) + "]", 1);
            if (!p) return std::unexpected(p.error());
            q.where.push_back(std::move(*p));
        }
    }

    if (auto ok = parse_spatial(near, box, q); !ok) return std::unexpected(ok.error());
    if (q.sort == QuerySort::distance && !q.near_point) {
        return fail("sort: \"distance\" needs `near` (the point distances are measured from)");
    }
    return q;
}

} // namespace engine::scene
