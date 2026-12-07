#include "engine/prefab/prefab_doc.hpp"

#include <algorithm>
#include <random>
#include <set>
#include <unordered_map>

#include <entt/entity/registry.hpp>

#include "engine/asset_db/asset_meta.hpp" // json_nesting_depth
#include "engine/asset_db/guid.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/scene/component_json.hpp"

namespace engine::prefab {

namespace {

using core::JsonFields;
using nlohmann::json;
using nlohmann::ordered_json;

constexpr std::size_t k_max_json_depth = 128;

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) { return std::unexpected(core::Error{std::move(message)}); }

[[nodiscard]] std::string where(std::string_view context, std::string_view what) {
    return context.empty() ? std::string(what) : std::string(context) + ": " + std::string(what);
}

[[nodiscard]] bool is_lower_hex(std::string_view s, std::size_t n) {
    return s.size() == n && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

// A name the registry knows (a typo'd component would otherwise fail at the first spawn).
[[nodiscard]] std::expected<void, core::Error> known_component(std::string_view context, std::string_view name) {
    if (scene::find_component_info(name) == nullptr) return fail(where(context, "unknown component '" + std::string(name) + "'"));
    return {};
}

[[nodiscard]] std::expected<json, core::Error> object_of_components(const json& value, std::string_view context) {
    if (!value.is_object()) return fail(where(context, "expected an object of components"));
    for (const auto& [name, body] : value.items()) {
        if (auto ok = known_component(context, name); !ok) return std::unexpected(ok.error());
        if (!body.is_object()) return fail(where(context, "component '" + name + "': expected an object"));
    }
    return value;
}

[[nodiscard]] std::expected<NodeOverride, core::Error> parse_override(const json& value, std::string_view context) {
    JsonFields f(value, std::string(context));
    NodeOverride out;
    std::string  name;
    std::string  parent;
    f.known({"name", "set", "add", "remove", "parent"});
    if (f.has("name")) {
        f.string("name", name, k_max_name_bytes);
        out.name = name;
    }
    if (f.has("parent")) {
        f.string("parent", parent, 4096);
        if (!is_node_path(parent)) f.fail("parent", "expected a node path ('' or ids joined by '/')");
        out.parent = parent;
    }
    if (const json* set = f.raw("set")) {
        auto ok = object_of_components(*set, std::string(context) + ".set");
        if (!ok) return std::unexpected(ok.error());
        out.set = *ok;
    }
    if (const json* add = f.raw("add")) {
        auto ok = object_of_components(*add, std::string(context) + ".add");
        if (!ok) return std::unexpected(ok.error());
        out.add = *ok;
    }
    if (const json* remove = f.raw("remove")) {
        if (!remove->is_array()) return fail(where(context, "remove: expected an array of component names"));
        for (const json& item : *remove) {
            if (!item.is_string()) return fail(where(context, "remove: expected component names (strings)"));
            if (auto ok = known_component(std::string(context) + ".remove", item.get_ref<const std::string&>()); !ok) return std::unexpected(ok.error());
            out.remove.push_back(item.get<std::string>());
        }
    }
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    return out;
}

[[nodiscard]] std::expected<AddedNode, core::Error> parse_added(const json& value, std::string_view context) {
    JsonFields f(value, std::string(context));
    AddedNode  out;
    f.string("id", out.id, 64).string("parent", out.parent, 4096).string("name", out.name, k_max_name_bytes);
    if (!f.has("id")) f.fail("id", "required");
    if (!f.has("parent")) f.fail("parent", "required (a node path; '' is the root)");
    if (!out.id.empty() && !is_node_id(out.id)) f.fail("id", "expected 8 lowercase hex digits");
    if (f.has("parent") && !is_node_path(out.parent)) f.fail("parent", "expected a node path ('' or ids joined by '/')");
    if (const json* components = f.raw("components")) {
        auto ok = object_of_components(*components, std::string(context) + ".components");
        if (!ok) return std::unexpected(ok.error());
        out.components = *ok;
    }
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    return out;
}

// The sections of a patch from a JSON object holding some of overrides / added / removed.
[[nodiscard]] std::expected<void, core::Error> read_patch_sections(const json* overrides, const json* added, const json* removed,
                                                                   std::string_view context, Patch& out) {
    if (overrides != nullptr) {
        if (!overrides->is_object()) return fail(where(context, "overrides: expected an object keyed by node path"));
        if (overrides->size() > k_max_nodes) return fail(where(context, "overrides: too many entries"));
        for (const auto& [path, body] : overrides->items()) {
            const std::string at = std::string(context) + (context.empty() ? "" : ".") + "overrides[\"" + path + "\"]";
            if (!is_node_path(path)) return fail(at + ": not a node path ('' is the root, children are ids joined by '/')");
            auto o = parse_override(body, at);
            if (!o) return std::unexpected(o.error());
            out.overrides.emplace(path, std::move(*o));
        }
    }
    if (added != nullptr) {
        if (!added->is_array()) return fail(where(context, "added: expected an array"));
        if (added->size() > k_max_nodes) return fail(where(context, "added: too many entries"));
        std::set<std::string> ids;
        for (std::size_t i = 0; i < added->size(); ++i) {
            const std::string at = std::string(context) + (context.empty() ? "" : ".") + "added[" + std::to_string(i) + "]";
            auto              a = parse_added((*added)[i], at);
            if (!a) return std::unexpected(a.error());
            if (!ids.insert(a->id).second) return fail(at + ".id: '" + a->id + "' is used by two added nodes");
            out.added.push_back(std::move(*a));
        }
    }
    if (removed != nullptr) {
        if (!removed->is_array()) return fail(where(context, "removed: expected an array of node paths"));
        if (removed->size() > k_max_nodes) return fail(where(context, "removed: too many entries"));
        for (const json& item : *removed) {
            if (!item.is_string() || !is_node_path(item.get_ref<const std::string&>()) || item.get_ref<const std::string&>().empty()) {
                return fail(where(context, "removed: expected node paths (strings; the root cannot be removed)"));
            }
            out.removed.push_back(item.get<std::string>());
        }
    }
    return {};
}

[[nodiscard]] std::expected<PrefabNode, core::Error> parse_node(const json& value, std::string_view context) {
    JsonFields  f(value, std::string(context));
    PrefabNode  out;
    std::string parent;
    f.string("id", out.id, 64).string("name", out.name, k_max_name_bytes);
    f.known({"parent", "components", "prefab", "overrides", "added", "removed", "transform"});
    if (!f.has("id")) f.fail("id", "required");
    if (!out.id.empty() && !is_node_id(out.id)) f.fail("id", "expected 8 lowercase hex digits");
    if (!f.has("parent")) {
        f.fail("parent", "required (a node id, or null for the root)");
    } else if (const json* p = f.raw("parent"); p != nullptr && !p->is_null()) {
        if (!p->is_string() || !is_node_id(p->get_ref<const std::string&>())) f.fail("parent", "expected a node id (8 lowercase hex digits) or null");
        else out.parent = p->get<std::string>();
    }
    const json* components = f.raw("components");
    const json* prefab = f.raw("prefab");
    const json* overrides = f.raw("overrides");
    const json* added = f.raw("added");
    const json* removed = f.raw("removed");
    const json* transform = f.raw("transform");
    if (components != nullptr && prefab != nullptr) f.fail("prefab", "a node is a component node (components) or an instance node (prefab), never both");
    if (components == nullptr && prefab == nullptr) f.fail("components", "a node needs components (a component node) or prefab (an instance node)");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    if (components != nullptr) {
        if (overrides != nullptr || added != nullptr || removed != nullptr || transform != nullptr) {
            return fail(where(context, "overrides, added, removed and transform belong to instance nodes (prefab); a component node keeps its transform in components"));
        }
        auto ok = object_of_components(*components, std::string(context) + ".components");
        if (!ok) return std::unexpected(ok.error());
        out.components = std::move(*ok);
    } else {
        auto ref = parse_prefab_ref(*prefab, std::string(context) + ".prefab");
        if (!ref) return std::unexpected(ref.error());
        out.prefab = std::move(*ref);
        if (auto ok = read_patch_sections(overrides, added, removed, context, out.patch); !ok) return std::unexpected(ok.error());
        if (transform != nullptr) {
            if (!transform->is_object()) return fail(where(context, "transform: expected an object (the transform component's fields)"));
            out.transform = *transform;
        }
    }
    return out;
}

// Parents exist, one root, no cycles, depth cap.
[[nodiscard]] std::expected<void, core::Error> validate_tree(const PrefabDoc& doc, std::string_view context) {
    std::unordered_map<std::string, std::size_t> index;
    index.reserve(doc.nodes.size());
    for (std::size_t i = 0; i < doc.nodes.size(); ++i) {
        const auto [it, inserted] = index.emplace(doc.nodes[i].id, i);
        if (!inserted) {
            return fail(where(context, "nodes[" + std::to_string(i) + "].id: '" + doc.nodes[i].id + "' is also the id of nodes[" + std::to_string(it->second) +
                                           "] (names '" + doc.nodes[it->second].name + "' and '" + doc.nodes[i].name + "')"));
        }
    }
    std::size_t roots = 0;
    for (std::size_t i = 0; i < doc.nodes.size(); ++i) {
        const PrefabNode& n = doc.nodes[i];
        if (!n.parent) {
            ++roots;
            continue;
        }
        if (index.count(*n.parent) == 0) {
            return fail(where(context, "nodes[" + std::to_string(i) + "] '" + n.name + "' (" + n.id + "): parent '" + *n.parent + "' is not a node of this file"));
        }
    }
    if (doc.nodes.empty()) return fail(where(context, "nodes: a prefab needs at least its root node"));
    if (roots != 1) return fail(where(context, "nodes: exactly one node has parent null (the root); found " + std::to_string(roots)));
    // Walk each node up: a cycle never reaches the root, a deep chain exceeds the cap.
    for (std::size_t i = 0; i < doc.nodes.size(); ++i) {
        std::size_t depth = 0;
        const PrefabNode* at = &doc.nodes[i];
        while (at->parent) {
            at = &doc.nodes[index.at(*at->parent)];
            if (++depth > k_max_node_depth) {
                return fail(where(context, "nodes[" + std::to_string(i) + "] '" + doc.nodes[i].name + "' (" + doc.nodes[i].id +
                                               "): parent links nest deeper than " + std::to_string(k_max_node_depth) + " levels, or form a cycle"));
            }
        }
    }
    return {};
}

} // namespace

bool is_node_id(std::string_view text) { return is_lower_hex(text, k_node_id_chars); }

bool is_node_path(std::string_view text) {
    if (text.empty()) return true;
    if (text.size() > 4096) return false;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t slash = text.find('/', start);
        const std::string_view part = text.substr(start, slash == std::string_view::npos ? std::string_view::npos : slash - start);
        if (!is_node_id(part)) return false;
        if (slash == std::string_view::npos) return true;
        start = slash + 1;
    }
    return false;
}

std::string mint_node_id(const std::function<std::uint32_t()>& random32, const std::function<bool(std::string_view)>& taken) {
    std::random_device rd;
    for (int attempt = 0; attempt < 1000; ++attempt) {
        const std::uint32_t v = random32 ? random32() : rd();
        char                buf[9];
        std::snprintf(buf, sizeof buf, "%08x", v);
        if (!taken || !taken(buf)) return buf;
    }
    return "00000000"; // 1000 collisions in 2^32: the caller's `taken` rejects everything
}

std::expected<PrefabRef, core::Error> parse_prefab_ref(const json& value, std::string_view context) {
    PrefabRef out;
    if (value.is_string()) {
        const std::string& text = value.get_ref<const std::string&>();
        if (text.size() > 4096) return fail(where(context, "too long"));
        if (text.starts_with("guid:")) {
            const auto guid = asset_db::guid_from_string(std::string_view(text).substr(5), /*lenient=*/true);
            if (!guid) return fail(where(context, "'guid:' needs 32 hex digits"));
            out.guid = asset_db::guid_to_string(*guid);
        } else {
            out.path = text;
        }
    } else if (value.is_object()) {
        JsonFields  f(value, std::string(context));
        std::string guid;
        f.string("guid", guid, 64).string("path", out.path, 4096);
        if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
        if (!guid.empty()) {
            const auto g = asset_db::guid_from_string(guid, /*lenient=*/true);
            if (!g) return fail(where(context, "guid: expected 32 hex digits"));
            out.guid = asset_db::guid_to_string(*g);
        }
    } else {
        return fail(where(context, "expected {guid, path} (or a path string)"));
    }
    if (out.empty()) return fail(where(context, "needs a guid or a path"));
    return out;
}

json prefab_ref_to_json(const PrefabRef& ref) {
    json out = json::object();
    if (!ref.guid.empty()) out["guid"] = ref.guid;
    if (!ref.path.empty()) out["path"] = ref.path;
    return out;
}

std::expected<Patch, core::Error> parse_patch(const json& object, std::string_view context) {
    JsonFields f(object, std::string(context));
    f.known({"overrides", "added", "removed"});
    const json* overrides = f.raw("overrides");
    const json* added = f.raw("added");
    const json* removed = f.raw("removed");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    Patch out;
    if (auto ok = read_patch_sections(overrides, added, removed, context, out); !ok) return std::unexpected(ok.error());
    return out;
}

std::expected<PrefabDoc, core::Error> parse_prefab(std::span<const std::byte> bytes, std::string_view context) {
    if (bytes.size() > k_max_file_bytes) return fail(where(context, "larger than " + std::to_string(k_max_file_bytes) + " bytes"));
    const char* text = reinterpret_cast<const char*>(bytes.data());
    if (asset_db::json_nesting_depth(std::string_view(text, bytes.size())) > k_max_json_depth) {
        return fail(where(context, "nested deeper than " + std::to_string(k_max_json_depth) + " levels"));
    }
    const json doc = json::parse(text, text + bytes.size(), nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded()) return fail(where(context, "not valid JSON (truncated?)"));
    return parse_prefab_json(doc, context);
}

std::expected<PrefabDoc, core::Error> parse_prefab_json(const json& doc, std::string_view context) {
    if (!doc.is_object()) return fail(where(context, "expected an object"));
    JsonFields   f(doc, std::string(context));
    std::int64_t format = 0;
    f.integer("format", format, 0, 1'000'000);
    f.known({"nodes", "base", "overrides", "added", "removed"});
    if (!f.has("format")) f.fail("format", "required");
    if (auto ok = f.ok() ? std::expected<void, core::Error>{} : f.finish(); !ok) return std::unexpected(ok.error());
    if (format > k_format) {
        return fail(where(context, "format " + std::to_string(format) + " is newer than this engine understands (" + std::to_string(k_format) + ")"));
    }
    if (format != k_format) return fail(where(context, "unsupported format " + std::to_string(format)));
    const json* nodes = f.raw("nodes");
    const json* base = f.raw("base");
    const json* overrides = f.raw("overrides");
    const json* added = f.raw("added");
    const json* removed = f.raw("removed");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    PrefabDoc out;
    out.format = static_cast<int>(format);
    if ((nodes != nullptr) == (base != nullptr)) {
        return fail(where(context, nodes != nullptr ? "a prefab has nodes or a base (a variant), not both"
                                                    : "needs nodes (a prefab) or a base (a variant)"));
    }
    if (nodes != nullptr) {
        if (overrides != nullptr || added != nullptr || removed != nullptr) {
            return fail(where(context, "overrides, added and removed belong to a variant (a document with a base)"));
        }
        if (!nodes->is_array()) return fail(where(context, "nodes: expected an array"));
        if (nodes->size() > k_max_nodes) return fail(where(context, "nodes: more than " + std::to_string(k_max_nodes) + " nodes"));
        out.nodes.reserve(nodes->size());
        for (std::size_t i = 0; i < nodes->size(); ++i) {
            auto node = parse_node((*nodes)[i], std::string(context) + (context.empty() ? "" : ": ") + "nodes[" + std::to_string(i) + "]");
            if (!node) return std::unexpected(node.error());
            out.nodes.push_back(std::move(*node));
        }
        if (auto ok = validate_tree(out, context); !ok) return std::unexpected(ok.error());
    } else {
        auto ref = parse_prefab_ref(*base, std::string(context) + (context.empty() ? "" : ": ") + "base");
        if (!ref) return std::unexpected(ref.error());
        out.base = std::move(*ref);
        if (auto ok = read_patch_sections(overrides, added, removed, context, out.patch); !ok) return std::unexpected(ok.error());
    }
    return out;
}

json patch_to_json(const Patch& patch) {
    json out = json::object();
    if (!patch.overrides.empty()) {
        json overrides = json::object();
        for (const auto& [path, o] : patch.overrides) {
            json entry = json::object();
            if (o.name) entry["name"] = *o.name;
            if (!o.set.empty()) entry["set"] = o.set;
            if (!o.add.empty()) entry["add"] = o.add;
            if (!o.remove.empty()) entry["remove"] = o.remove;
            if (o.parent) entry["parent"] = *o.parent;
            overrides[path] = std::move(entry);
        }
        out["overrides"] = std::move(overrides);
    }
    if (!patch.added.empty()) {
        json added = json::array();
        for (const AddedNode& a : patch.added) {
            added.push_back(json{{"id", a.id}, {"parent", a.parent}, {"name", a.name}, {"components", a.components}});
        }
        out["added"] = std::move(added);
    }
    if (!patch.removed.empty()) out["removed"] = patch.removed;
    return out;
}

json prefab_to_json(const PrefabDoc& doc) {
    json out = json::object();
    out["format"] = doc.format;
    if (doc.is_variant()) {
        out["base"] = prefab_ref_to_json(*doc.base);
        const json p = patch_to_json(doc.patch);
        for (const auto& [k, v] : p.items()) out[k] = v;
        return out;
    }
    json nodes = json::array();
    for (const PrefabNode& n : doc.nodes) {
        json node = json::object();
        node["id"] = n.id;
        node["parent"] = n.parent ? json(*n.parent) : json(nullptr);
        node["name"] = n.name;
        if (n.is_instance()) {
            node["prefab"] = prefab_ref_to_json(*n.prefab);
            if (n.transform) node["transform"] = *n.transform;
            const json p = patch_to_json(n.patch);
            for (const auto& [k, v] : p.items()) node[k] = v;
        } else {
            node["components"] = n.components;
        }
        nodes.push_back(std::move(node));
    }
    out["nodes"] = std::move(nodes);
    return out;
}

namespace {

// nlohmann::json sorts object keys; the document keeps a fixed, readable order instead.
ordered_json ordered(const json& v, int depth);

ordered_json ordered_object(const json& obj, std::initializer_list<std::string_view> first, bool /*unused*/) {
    ordered_json out = ordered_json::object();
    for (const std::string_view key : first) {
        if (const auto it = obj.find(std::string(key)); it != obj.end()) out[std::string(key)] = ordered(*it, 0);
    }
    for (const auto& [k, v] : obj.items()) {
        if (std::find(first.begin(), first.end(), k) != first.end()) continue;
        out[k] = ordered(v, 0);
    }
    return out;
}

ordered_json ordered(const json& v, int depth) {
    if (depth > static_cast<int>(k_max_json_depth)) return ordered_json(nullptr);
    if (v.is_object()) {
        ordered_json out = ordered_json::object();
        for (const auto& [k, item] : v.items()) out[k] = ordered(item, depth + 1);
        return out;
    }
    if (v.is_array()) {
        ordered_json out = ordered_json::array();
        for (const json& item : v) out.push_back(ordered(item, depth + 1));
        return out;
    }
    return ordered_json(v);
}

} // namespace

std::string write_prefab(const PrefabDoc& doc) {
    const json   plain = prefab_to_json(doc);
    ordered_json out = ordered_json::object();
    out["format"] = doc.format;
    if (doc.is_variant()) {
        out["base"] = ordered(plain["base"], 0);
        for (const char* key : {"overrides", "added", "removed"}) {
            if (const auto it = plain.find(key); it != plain.end()) out[key] = ordered(*it, 0);
        }
    } else {
        ordered_json nodes = ordered_json::array();
        for (const json& node : plain["nodes"]) {
            ordered_json n = ordered_object(node, {"id", "parent", "name", "components", "prefab", "transform", "overrides", "added", "removed"}, false);
            nodes.push_back(std::move(n));
        }
        out["nodes"] = std::move(nodes);
    }
    return out.dump(2, ' ', false, ordered_json::error_handler_t::replace) + "\n";
}

std::expected<void, core::Error> check_component_bodies(const json& components, std::string_view context) {
    entt::registry registry;
    const entt::entity e = registry.create();
    std::vector<std::string_view> names;
    for (const auto& item : components.items()) names.push_back(item.key());
    const auto infos = scene::component_infos();
    const auto rank = [&](std::string_view n) {
        for (std::size_t i = 0; i < infos.size(); ++i) {
            if (infos[i].name == n) return i;
        }
        return infos.size();
    };
    std::sort(names.begin(), names.end(), [&](std::string_view a, std::string_view b) { return rank(a) < rank(b); });
    for (const std::string_view name : names) {
        const scene::ComponentInfo* info = scene::find_component_info(name);
        if (info == nullptr || !info->writable) continue; // read-only: the loader owns it (mesh provenance)
        if (auto ok = scene::apply_component(registry, e, name, components.at(std::string(name)), /*strict=*/false); !ok) {
            return fail(where(context, "component '" + std::string(name) + "': " + ok.error().message));
        }
    }
    return {};
}

std::expected<void, core::Error> check_components(const PrefabDoc& doc, std::string_view context) {
    const auto apply_all = [&](const json& components, const std::string& what) { return check_component_bodies(components, where(context, what)); };
    for (const PrefabNode& n : doc.nodes) {
        if (n.is_instance()) {
            for (const AddedNode& a : n.patch.added) {
                if (auto ok = apply_all(a.components, "node " + n.id + " added " + a.id); !ok) return ok;
            }
            continue;
        }
        if (auto ok = apply_all(n.components, "node " + n.id + " '" + n.name + "'"); !ok) return ok;
    }
    for (const AddedNode& a : doc.patch.added) {
        if (auto ok = apply_all(a.components, "added node " + a.id + " '" + a.name + "'"); !ok) return ok;
    }
    return {};
}

void merge_override_value(json& base, const json& delta) {
    // Q5 (docs/design/prefabs.md §13): whole-array replace. Objects merge field by field;
    // scalars, arrays and null replace. Keyed-list merging, if chosen, changes only this function.
    if (base.is_object() && delta.is_object()) {
        for (const auto& [key, value] : delta.items()) {
            auto it = base.find(key);
            if (it != base.end() && it->is_object() && value.is_object()) merge_override_value(*it, value);
            else base[key] = value;
        }
        return;
    }
    base = delta;
}

} // namespace engine::prefab
