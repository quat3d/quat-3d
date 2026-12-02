#pragma once

// Entity queries (ROADMAP A14.2, issue #326): entities by component set,
// field predicates and spatial filters, sorted and paged. The remote
// `scene.query` method and Lua's `scene.query` share this one parser and
// evaluator, so both accept the same spec (docs/remote-control.md has the
// language):
//
//     {all:[..], any:[..], none:[..], name?, name_contains?,
//      where:[<predicate>..], near:{point, radius}, box:{min, max},
//      sort:"id"|"name"|"distance", cursor? | offset?, limit?}
//
// A predicate is a small typed JSON AST, never a string DSL:
//
//     {component, field?, op, value?}      leaf: eq ne lt le gt ge in contains exists
//     {and:[..]} | {or:[..]} | {not:<predicate>}
//
// `field` is a dotted path into the component's JSON (as scene.get shows
// it): object keys, array indices, and x / y / z / w for indices 0..3
// ("position.y"). Everything is validated by parse_query with a message
// naming the exact parameter, so a model can correct its request.
//
// Comparisons: an integer field (entity ids, counts) compares exactly with
// any number; a float field compares with float precision. A field whose type cannot be
// compared with the operand (a string against a number) is an error naming
// the predicate, the field and both types, not a silent mismatch. A null
// field (an optional field that is unset) simply does not match.
//
// Paging: `cursor` (from the previous page's `next`) is keyset paging on the
// sort key and the entity id, so entities added or removed between pages
// never make a page skip or repeat one; `offset` is positional and can.
//
// Evaluation never scans the whole registry when the spec names a
// component: it walks the smallest entt storage among the required
// components (`all`, and leaves at the top level of `where`), then checks
// the rest per candidate.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {

struct ComponentCodec;
class ComponentRegistry;

// Leaf comparison operators.
enum class QueryOp : std::uint8_t { eq, ne, lt, le, gt, ge, in, contains, exists };

// One node of a `where` predicate tree.
struct QueryPredicate {
    enum class Kind : std::uint8_t { leaf, all_of, any_of, negate };
    Kind kind = Kind::leaf;
    // Leaf: the component (a codec of the registry the query was parsed
    // against), the path into its JSON (each segment an object key or an
    // array index), the operator and its operand.
    const ComponentCodec*    codec = nullptr;
    std::string              component;
    std::string              field;    // as written, for messages
    std::vector<std::string> path;
    QueryOp                  op = QueryOp::eq;
    nlohmann::json           value;
    // and / or: the operands; not: one operand.
    std::vector<QueryPredicate> children;
    // Where the node sits in the spec ("where[1].or[0]"), for messages.
    std::string              location;
};

enum class QuerySort : std::uint8_t { id, name, distance };

// A position in a sort order: the last entity of a page, by its sort key and
// id. encode_query_cursor / parse_query turn it into the opaque `cursor`.
struct QueryCursor {
    QuerySort     sort = QuerySort::id;
    std::uint64_t id = 0;
    std::string   name;            // QuerySort::name
    float         distance = 0.0F; // QuerySort::distance (exact bits)
};

struct Query {
    std::vector<const ComponentCodec*> all;
    std::vector<const ComponentCodec*> any;
    std::vector<const ComponentCodec*> none;
    std::optional<std::string>         name;          // exact
    std::string                        name_contains; // empty: no filter
    std::vector<QueryPredicate>        where;         // implicit and
    // Spatial filters on the entity's exact world position.
    std::optional<glm::vec3> near_point;
    float                    near_radius = 0.0F;
    std::optional<glm::vec3> box_min;
    std::optional<glm::vec3> box_max;
    QuerySort   sort = QuerySort::id;
    std::optional<QueryCursor> after; // keyset paging: hits strictly after it
    std::size_t offset = 0;
    std::size_t limit = 100;
    // Compute world positions for the hits of the page (spatial filters
    // compute them regardless). Callers that do not report them skip it.
    bool positions = true;
};

// Bounds on a spec, so one request cannot make the engine do unbounded work.
struct QueryLimits {
    std::size_t max_limit = 1000;       // largest page
    std::size_t max_components = 32;    // per all / any / none list
    std::size_t max_nodes = 64;         // predicate nodes in `where`
    std::size_t max_depth = 8;          // nesting of and / or / not
    std::size_t max_in_values = 256;    // operands of `in`
    std::size_t max_path_segments = 8;  // segments of a field path
    std::size_t default_limit = 100;
};

// Parses and validates `spec` against `registry`'s components. Unknown keys,
// unknown components (the message lists the known ones), malformed
// predicates and out-of-range numbers are errors naming the parameter.
// Unknown keys are refused at every level; callers that read extra keys
// themselves (the remote handler's `fields`) pass them in `extra_keys`.
[[nodiscard]] std::expected<Query, core::Error>
parse_query(const nlohmann::json& spec, const ComponentRegistry& registry,
            const QueryLimits& limits = {}, const std::vector<std::string>& extra_keys = {});

// A field path ("position.y") split and checked; the error names `where`.
[[nodiscard]] std::expected<std::vector<std::string>, core::Error>
parse_field_path(const std::string& field, std::string_view where, std::size_t max_segments);

// The value at `path` inside `value` (nullptr when absent). Array segments
// accept indices and x / y / z / w.
[[nodiscard]] const nlohmann::json* resolve_field_path(const nlohmann::json& value,
                                                       const std::vector<std::string>& path);

struct QueryHit {
    entt::entity entity{};
    glm::vec3    world_position{0.0F};
    float        distance = 0.0F; // to near_point; 0 without one
};

struct QueryResult {
    std::vector<QueryHit> hits;    // the requested page, in sort order
    std::size_t           total = 0;   // every match (before cursor / offset / limit)
    // Where the next page starts; null when this page holds the last match.
    std::optional<QueryCursor> next;
    std::size_t           scanned = 0; // candidates examined
    // Field predicates that matched no field on any entity carrying their
    // component (a likely misspelt field), as "where[0]: ...".
    std::vector<std::string> warnings;
};

// Runs `query` over the scene's entities (those with a Transform).
// Deterministic: ties in name and distance order fall back to the entity id.
// Fails when a predicate compares a field with an operand of another type.
[[nodiscard]] std::expected<QueryResult, core::Error> run_query(const entt::registry& registry,
                                                               const Query& query);

// The opaque `cursor` string for `cursor` (parse_query reads it back).
[[nodiscard]] std::string encode_query_cursor(const QueryCursor& cursor);

// The entity's exact world position (local transforms composed up the
// parent chain, so edits made this frame are seen).
[[nodiscard]] glm::vec3 exact_world_position(const entt::registry& registry, entt::entity e);

} // namespace engine::scene
