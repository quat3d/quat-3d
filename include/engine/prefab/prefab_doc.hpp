#pragma once

// The prefab document (ROADMAP E3.1, docs/design/prefabs.md §4): `<name>.prefab.json`,
// a tree of nodes with stable ids, or a variant (a base prefab plus a patch).
//
//   { "format": 1, "nodes": [ { "id": "a1b2c3d4", "parent": null, "name": "Rifleman",
//                               "components": { "transform": {...}, "mesh": {...} } },
//                             { "id": "d4b0be09", "parent": "a1b2c3d4",
//                               "prefab": {"guid": "...", "path": "..."},
//                               "transform": {...}, "overrides": {...} } ] }
//
//   { "format": 1, "base": {"guid": "...", "path": "..."},
//     "overrides": {...}, "added": [...], "removed": [...] }
//
// Everything is untrusted input read through core::JsonFields: unknown keys are errors
// naming the known ones, every limit is an error naming what exceeded it. No exceptions.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"

namespace engine::prefab {

inline constexpr int           k_format = 1;
inline constexpr std::uint64_t k_max_file_bytes = 4ULL << 20U; // per file (§4.1)
inline constexpr std::size_t   k_max_nodes = 100'000;          // per file and per resolved prefab
inline constexpr std::size_t   k_max_node_depth = 64;          // levels of parent links in one file
inline constexpr std::size_t   k_max_chain_depth = 8;          // nested prefabs and variant bases (D5)
inline constexpr std::size_t   k_max_name_bytes = 256;
inline constexpr std::size_t   k_node_id_chars = 8;

// A reference to another prefab as the document writes it: `{guid?, path?}` (an AssetRef;
// a bare path string is accepted too). The GUID wins when both are there.
struct PrefabRef {
    std::string guid; // 32 lowercase hex digits, or empty
    std::string path; // project-relative, or empty
    [[nodiscard]] bool operator==(const PrefabRef&) const = default;
    [[nodiscard]] bool empty() const { return guid.empty() && path.empty(); }
};

// Changes to one node of a resolved prefab, keyed by node path in `Patch::overrides`
// ("" = the root). `set` holds component deltas, `add` whole components the node lacks.
struct NodeOverride {
    std::optional<std::string> name;
    nlohmann::json             set = nlohmann::json::object();
    nlohmann::json             add = nlohmann::json::object();
    std::vector<std::string>   remove; // component names
    std::optional<std::string> parent; // a node path: re-parent inside the instance
    [[nodiscard]] bool empty() const { return !name && set.empty() && add.empty() && remove.empty() && !parent; }
};

// A node an instance or variant adds; its id is from that instance's own id space.
struct AddedNode {
    std::string    id;
    std::string    parent; // a node path ("" = the root)
    std::string    name;
    nlohmann::json components = nlohmann::json::object();
};

// A reference plus a patch (D4, D5): what an instance node, a variant and a scene instance carry.
struct Patch {
    std::map<std::string, NodeOverride> overrides; // by node path
    std::vector<AddedNode>              added;
    std::vector<std::string>            removed; // node paths
    [[nodiscard]] bool empty() const { return overrides.empty() && added.empty() && removed.empty(); }
};

// One node of a prefab file: a component node (`components`) or an instance node (`prefab`).
struct PrefabNode {
    std::string                id;     // 8 lowercase hex digits, unique in the file
    std::optional<std::string> parent; // a node id; null for the one root
    std::string                name;
    nlohmann::json             components = nlohmann::json::object(); // component nodes
    std::optional<PrefabRef>   prefab;                                // instance nodes
    Patch                      patch;                                 // instance nodes
    std::optional<nlohmann::json> transform;                          // instance nodes: the placement
    [[nodiscard]] bool is_instance() const { return prefab.has_value(); }
};

struct PrefabDoc {
    int                    format = k_format;
    std::vector<PrefabNode> nodes; // empty for a variant
    std::optional<PrefabRef> base; // a variant
    Patch                    patch; // a variant's overrides / added / removed
    [[nodiscard]] bool is_variant() const { return base.has_value(); }
};

// Parses and validates `bytes` (a file read through read_confined). Checks: size, JSON
// nesting, format (a newer one is refused), unknown keys, node ids (8 lowercase hex,
// unique: a duplicate names both nodes), exactly one root, parents that exist, no parent
// cycles, depth and node-count caps, a node being a component node XOR an instance node,
// component names the registry knows (the node and component are named), and the shape of
// every patch. Component bodies are not decoded here (see check_components).
// `context` prefixes messages (the file's path).
[[nodiscard]] std::expected<PrefabDoc, core::Error> parse_prefab(std::span<const std::byte> bytes, std::string_view context = {});
[[nodiscard]] std::expected<PrefabDoc, core::Error> parse_prefab_json(const nlohmann::json& doc, std::string_view context = {});

// The text of `doc`: two-space indent, keys in a fixed order, nodes and entries in the
// author's order (so an edit is a small diff), a trailing newline. parse_prefab(write)
// gives the same document back.
[[nodiscard]] std::string write_prefab(const PrefabDoc& doc);
[[nodiscard]] nlohmann::json prefab_to_json(const PrefabDoc& doc);

// Applies every component body of `doc` (component nodes, and added nodes in patches) to a
// scratch registry through the scene codecs, so a body the codecs would refuse is an error
// naming the node and the component. Separate from parse so a tool can read a document whose
// bodies this build does not know.
// Applies one node's component bodies through the scene codecs (canonical order, on a scratch
// registry), so a bad field value is an error naming the component; `context` prefixes the message.
[[nodiscard]] std::expected<void, core::Error> check_component_bodies(const nlohmann::json& components, std::string_view context = {});
[[nodiscard]] std::expected<void, core::Error> check_components(const PrefabDoc& doc, std::string_view context = {});

// A fresh node id: 8 lowercase hex digits from `random32` (default: a random device), not
// in `taken`.
[[nodiscard]] std::string mint_node_id(const std::function<std::uint32_t()>& random32, const std::function<bool(std::string_view)>& taken);
[[nodiscard]] bool is_node_id(std::string_view text);

// "" is the root; otherwise ids joined by '/': "7e10aa02" or "d4b0be09/7e10aa02" (an instance
// node, then a node inside it). The path of an instance node is the path of the inner root.
[[nodiscard]] bool is_node_path(std::string_view text);

// Patch <-> JSON (the `overrides` / `added` / `removed` sections), shared by documents and scenes.
[[nodiscard]] std::expected<Patch, core::Error> parse_patch(const nlohmann::json& object, std::string_view context);
[[nodiscard]] nlohmann::json                    patch_to_json(const Patch& patch);
[[nodiscard]] std::expected<PrefabRef, core::Error> parse_prefab_ref(const nlohmann::json& value, std::string_view context);
[[nodiscard]] nlohmann::json                        prefab_ref_to_json(const PrefabRef& ref);

// THE function that merges an override's component delta into a value (design §13 question 5,
// §11): objects merge recursively, scalars and arrays replace, `null` is a value. If the owner
// chooses keyed-list merging for array fields, this is the one place that changes.
void merge_override_value(nlohmann::json& base, const nlohmann::json& delta);

} // namespace engine::prefab
