#pragma once

// Resolving a prefab (ROADMAP E3.1, docs/design/prefabs.md D4, D5): a prefab file, its nested
// prefabs and its variant bases flatten to one list of nodes with paths and component JSON.
// No scene is involved; E3.2 builds entities from the result.
//
// Paths: the root is ""; a node of the file is its id; a node inside a nested instance is the
// instance node's path, '/', the inner node's path ("d4b0be09/7e10aa02"); the instance node
// itself is the inner root, so its path is just "d4b0be09". Overrides address nodes by these.
//
// Orphans (an override on a component, node or field the prefab no longer has) are
// diagnostics, never errors (D7); structural problems (a cycle, a missing base, a node cap,
// an added id that collides) are errors naming the path.

#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"
#include "engine/prefab/prefab_doc.hpp"

namespace engine::prefab {

struct Diagnostic {
    enum class Severity : std::uint8_t { info, warning, error };
    Severity    severity = Severity::warning;
    std::string prefab;  // the file the problem is in (path)
    std::string node;    // a node path ("" = the root, or the whole file)
    std::string message;
};

struct ResolvedNode {
    std::string    path;        // "" for the root
    std::string    parent_path; // "" for the root's children; unused for the root
    bool           is_root = false;
    std::string    id;          // the last id of `path` ("" for the root)
    std::string    name;
    nlohmann::json components = nlohmann::json::object();
    std::string    origin;      // the prefab file (path) that defines the node
};

// One file the resolved result depends on.
struct ChainEntry {
    PrefabRef     ref; // guid and path
    std::uint64_t content_hash = 0;
};

struct ResolvedPrefab {
    std::vector<ResolvedNode> nodes; // the root first; every parent before its children
    std::vector<ChainEntry>   chain; // the prefab, its bases and nested prefabs, in discovery order
    std::uint64_t             hash = 0; // of the chain's contents: changes when any of them does
    std::vector<Diagnostic>   diagnostics;
    [[nodiscard]] const ResolvedNode* find(std::string_view path) const;
};

// A document and where it came from.
struct LoadedPrefab {
    PrefabDoc     doc;
    PrefabRef     ref; // canonical: the GUID (when it has one) and the current path
    std::uint64_t content_hash = 0;
};
using PrefabLoader = std::function<std::expected<LoadedPrefab, core::Error>(const PrefabRef&)>;

// Resolves `root` (and its chain). Errors: a ref the loader cannot find, a cycle ("a -> b -> a"),
// a chain deeper than k_max_chain_depth, more than k_max_nodes nodes, a patch that cannot apply
// (a re-parent into a node's own subtree, an added node whose parent or id is wrong).
[[nodiscard]] std::expected<ResolvedPrefab, core::Error> resolve_prefab(const PrefabRef& root, const PrefabLoader& load);

// The same for a reference plus a patch: what a scene instance is (E3.2).
[[nodiscard]] std::expected<ResolvedPrefab, core::Error> resolve_prefab(const PrefabRef& root, const Patch& patch, const PrefabLoader& load);

// Applies `patch` to an already resolved node list (overrides, then removed, then added: a node an
// override re-parents out of a removed subtree survives).
// `label` names the file or instance in diagnostics and errors.
[[nodiscard]] std::expected<void, core::Error> apply_patch(ResolvedPrefab& target, const Patch& patch, std::string_view label);

} // namespace engine::prefab
