#include "engine/prefab/resolve.hpp"

#include <algorithm>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include "engine/core/xxhash64.hpp"

namespace engine::prefab {

namespace {

using nlohmann::json;

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) { return std::unexpected(core::Error{std::move(message)}); }

[[nodiscard]] std::string label_of(const PrefabRef& r) { return r.path.empty() ? "guid " + r.guid : r.path; }

void warn(ResolvedPrefab& r, std::string_view prefab, std::string_view node, std::string message) {
    r.diagnostics.push_back({Diagnostic::Severity::warning, std::string(prefab), std::string(node), std::move(message)});
}

[[nodiscard]] std::string join_path(std::string_view base, std::string_view rel) {
    if (base.empty()) return std::string(rel);
    if (rel.empty()) return std::string(base);
    return std::string(base) + "/" + std::string(rel);
}

// Is `path` inside the subtree of `ancestor` (or equal)? By parent links.
using PathIndex = std::unordered_map<std::string, std::size_t>;

[[nodiscard]] PathIndex index_paths(const ResolvedPrefab& r) {
    PathIndex out;
    out.reserve(r.nodes.size());
    for (std::size_t i = 0; i < r.nodes.size(); ++i) out.emplace(r.nodes[i].path, i);
    return out;
}

[[nodiscard]] const ResolvedNode* find_indexed(const ResolvedPrefab& r, const PathIndex& index, const std::string& path) {
    const auto it = index.find(path);
    return it == index.end() ? nullptr : &r.nodes[it->second];
}

[[nodiscard]] bool in_subtree(const ResolvedPrefab& r, const PathIndex& index, std::string_view path, std::string_view ancestor) {
    std::string_view at = path;
    for (std::size_t guard = 0; guard <= r.nodes.size(); ++guard) {
        if (at == ancestor) return true;
        const ResolvedNode* n = find_indexed(r, index, std::string(at));
        if (n == nullptr || n->is_root) return false;
        at = n->parent_path;
    }
    return false;
}

// Reorders so every parent precedes its children (stable among siblings).
void order_parents_first(ResolvedPrefab& r) {
    std::unordered_map<std::string, std::vector<std::size_t>> children;
    std::size_t                                               root = r.nodes.size();
    for (std::size_t i = 0; i < r.nodes.size(); ++i) {
        if (r.nodes[i].is_root) root = i;
        else children[r.nodes[i].parent_path].push_back(i);
    }
    if (root == r.nodes.size()) return;
    std::vector<ResolvedNode> out;
    out.reserve(r.nodes.size());
    std::vector<std::size_t> stack{root};
    // Breadth-first keeps siblings together and the file's order within a level.
    std::vector<std::size_t> queue{root};
    for (std::size_t head = 0; head < queue.size(); ++head) {
        out.push_back(std::move(r.nodes[queue[head]]));
        const auto it = children.find(out.back().path);
        if (it == children.end()) continue;
        for (const std::size_t c : it->second) queue.push_back(c);
    }
    r.nodes = std::move(out);
}

struct Context {
    const PrefabLoader&      load;
    std::vector<std::string> stack;  // keys (GUID, else path) of the prefabs being resolved
    std::vector<std::string> labels; // their paths, for messages
    std::set<std::string>    seen_chain;
    ResolvedPrefab*          sink = nullptr; // chain + diagnostics of the whole resolve
    // Each prefab ref is loaded and resolved once per resolve call (instances copy the result).
    std::unordered_map<std::string, ResolvedPrefab> memo;
    std::size_t                                     work = 0; // loads + nodes copied, against k_max_work
};

// Total work one resolve call may do: loads plus every node an instance copies in (counted before
// its patch shrinks it), so a prefab that fans out and removes everything still ends (review of #692).
constexpr std::size_t k_max_work = 1'000'000;

[[nodiscard]] bool charge(Context& ctx, std::size_t units) {
    ctx.work += units;
    return ctx.work <= k_max_work;
}

[[nodiscard]] std::string work_text(std::string_view here) {
    return std::string(here) + ": resolving needs more than " + std::to_string(k_max_work) +
           " units of work (nodes copied out of nested prefabs, counted before patches remove any): too much fan-out";
}

[[nodiscard]] std::expected<ResolvedPrefab, core::Error> resolve_ref(const PrefabRef& ref, Context& ctx);

[[nodiscard]] std::string cycle_text(const Context& ctx, const std::string& key, const std::string& label) {
    std::string out;
    bool        on = false;
    for (std::size_t i = 0; i < ctx.stack.size(); ++i) {
        if (ctx.stack[i] == key) on = true;
        if (on) out += ctx.labels[i] + " -> ";
    }
    return out + label;
}

// A flat result from a document with component nodes and instance nodes.
[[nodiscard]] std::expected<ResolvedPrefab, core::Error> flatten_nodes(const LoadedPrefab& file, Context& ctx) {
    const PrefabDoc&                                  doc = file.doc;
    const std::string                                 here = file.ref.path.empty() ? file.ref.guid : file.ref.path;
    std::unordered_map<std::string, const PrefabNode*> by_id;
    std::unordered_map<std::string, std::vector<const PrefabNode*>> children;
    const PrefabNode*                                 root = nullptr;
    for (const PrefabNode& n : doc.nodes) {
        by_id[n.id] = &n;
        if (n.parent) children[*n.parent].push_back(&n);
        else root = &n;
    }
    ResolvedPrefab out;
    if (root == nullptr) return fail(here + ": nodes: no root node");
    std::vector<const PrefabNode*> queue{root};
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const PrefabNode& n = *queue[head];
        const bool        is_root = &n == root;
        const std::string path = is_root ? std::string() : n.id;
        const std::string parent_path = is_root ? std::string() : (n.parent && *n.parent == root->id ? std::string() : *n.parent);
        if (!n.is_instance()) {
            ResolvedNode r;
            r.path = path;
            r.parent_path = parent_path;
            r.is_root = is_root;
            r.id = n.id;
            r.name = n.name;
            r.components = n.components;
            r.origin = here;
            out.nodes.push_back(std::move(r));
        } else {
            auto inner = resolve_ref(*n.prefab, ctx);
            if (!inner) return fail(here + ": node " + n.id + " '" + n.name + "' (nested prefab " + label_of(*n.prefab) + "): " + inner.error().message);
            if (!charge(ctx, inner->nodes.size())) return fail(work_text(here) + " (at node " + n.id + ")");
            if (!n.patch.empty()) {
                if (auto ok = apply_patch(*inner, n.patch, here + " node " + n.id); !ok) return std::unexpected(ok.error());
            }
            for (ResolvedNode& m : inner->nodes) {
                const bool inner_root = m.is_root;
                const std::string rel = m.path;
                m.path = join_path(path, rel);
                if (inner_root) {
                    m.parent_path = parent_path;
                    m.is_root = is_root;
                    m.id = n.id;
                    if (!n.name.empty()) m.name = n.name;
                    if (n.transform) {
                        json& transform = m.components["transform"];
                        if (!transform.is_object()) transform = json::object();
                        merge_override_value(transform, *n.transform);
                        if (auto ok = check_component_bodies(m.components, here + " node " + n.id + " (instance transform)"); !ok) return fail(ok.error().message);
                    }
                } else {
                    m.parent_path = join_path(path, m.parent_path);
                }
            }
            for (Diagnostic& d : inner->diagnostics) out.diagnostics.push_back(std::move(d));
            for (ResolvedNode& m : inner->nodes) out.nodes.push_back(std::move(m));
        }
        if (out.nodes.size() > k_max_nodes) {
            return fail(here + ": the resolved prefab has more than " + std::to_string(k_max_nodes) + " nodes (at node " + n.id + ")");
        }
        const auto it = children.find(n.id);
        if (it != children.end()) {
            for (const PrefabNode* c : it->second) queue.push_back(c);
        }
    }
    return out;
}

std::expected<ResolvedPrefab, core::Error> resolve_ref(const PrefabRef& ref, Context& ctx) {
    if (ctx.stack.size() >= k_max_chain_depth) {
        std::string chain;
        for (const std::string& s : ctx.labels) chain += s + " -> ";
        return fail("nesting and variant bases go deeper than " + std::to_string(k_max_chain_depth) + " levels: " + chain + label_of(ref));
    }
    const std::string memo_key = ref.guid + "|" + ref.path;
    if (const auto hit = ctx.memo.find(memo_key); hit != ctx.memo.end()) {
        if (!charge(ctx, 1 + hit->second.nodes.size())) return fail(work_text(label_of(ref)));
        return hit->second;
    }
    if (!charge(ctx, 1)) return fail(work_text(label_of(ref)));
    auto loaded = ctx.load(ref);
    if (!loaded) return fail(loaded.error().message);
    const std::string label = loaded->ref.path.empty() ? loaded->ref.guid : loaded->ref.path;
    const std::string key = loaded->ref.guid.empty() ? loaded->ref.path : loaded->ref.guid;
    for (const std::string& s : ctx.stack) {
        if (s == key) return fail("prefab cycle: " + cycle_text(ctx, key, label));
    }
    ctx.stack.push_back(key);
    ctx.labels.push_back(label);
    if (ctx.seen_chain.insert(key).second) ctx.sink->chain.push_back({loaded->ref, loaded->content_hash});
    std::expected<ResolvedPrefab, core::Error> out = fail("");
    if (loaded->doc.is_variant()) {
        auto base = resolve_ref(*loaded->doc.base, ctx);
        if (!base) {
            out = fail(label + ": base " + label_of(*loaded->doc.base) + ": " + base.error().message);
        } else if (auto ok = apply_patch(*base, loaded->doc.patch, label); !ok) {
            out = std::unexpected(ok.error());
        } else {
            out = std::move(*base);
        }
    } else {
        out = flatten_nodes(*loaded, ctx);
    }
    ctx.stack.pop_back();
    ctx.labels.pop_back();
    if (out) ctx.memo.emplace(memo_key, *out);
    return out;
}

} // namespace

const ResolvedNode* ResolvedPrefab::find(std::string_view path) const {
    for (const ResolvedNode& n : nodes) {
        if (n.path == path) return &n;
    }
    return nullptr;
}

std::expected<void, core::Error> apply_patch(ResolvedPrefab& target, const Patch& patch, std::string_view label) {
    const std::string who(label);
    PathIndex         index = index_paths(target);
    // 1. overrides (re-parenting first lets a child leave a subtree that is then removed).
    for (const auto& [path, o] : patch.overrides) {
        const auto it = index.find(path);
        if (it == index.end()) {
            warn(target, who, path, "overrides a node the prefab does not have (orphaned)");
            continue;
        }
        ResolvedNode& n = target.nodes[it->second];
        if (o.name) n.name = *o.name;
        for (const auto& [component, delta] : o.set.items()) {
            auto c = n.components.find(component);
            if (c == n.components.end()) {
                warn(target, who, path, "sets component '" + component + "', which the node does not have (orphaned)");
                continue;
            }
            merge_override_value(*c, delta);
        }
        for (const auto& [component, body] : o.add.items()) {
            auto c = n.components.find(component);
            if (c == n.components.end()) n.components[component] = body;
            else merge_override_value(*c, body); // the prefab gained it meanwhile: a delta over the new component (D7)
        }
        for (const std::string& component : o.remove) {
            if (n.components.erase(component) == 0) warn(target, who, path, "removes component '" + component + "', which the node does not have (orphaned)");
        }
        if (!o.set.empty() || !o.add.empty()) {
            if (auto ok = check_component_bodies(n.components, who + ": node '" + path + "'"); !ok) return fail(ok.error().message);
        }
        if (o.parent) {
            const std::string& to = *o.parent;
            if (n.is_root) return fail(who + ": override of the root: the root has no parent");
            if (find_indexed(target, index, to) == nullptr) return fail(who + ": override of node '" + path + "': parent '" + to + "' is not a node");
            if (in_subtree(target, index, to, path)) return fail(who + ": override of node '" + path + "': parent '" + to + "' is inside the node's own subtree");
            n.parent_path = to;
        }
    }
    // 2. removed: each subtree goes (a node an override re-parented out of it survives).
    std::unordered_set<std::string> gone;
    for (const std::string& path : patch.removed) {
        const ResolvedNode* n = find_indexed(target, index, path);
        if (n == nullptr) {
            warn(target, who, path, "removes a node the prefab does not have (orphaned)");
            continue;
        }
        if (n->is_root) return fail(who + ": the root cannot be removed");
        gone.insert(path);
    }
    if (!gone.empty()) {
        std::unordered_set<std::string> dead;
        std::vector<ResolvedNode>       kept;
        for (ResolvedNode& n : target.nodes) {
            if (!n.is_root && (gone.count(n.path) != 0 || dead.count(n.parent_path) != 0)) {
                dead.insert(n.path);
                continue;
            }
            kept.push_back(std::move(n));
        }
        target.nodes = std::move(kept);
        index = index_paths(target);
    }
    // 3. added.
    for (const AddedNode& a : patch.added) {
        if (find_indexed(target, index, a.id) != nullptr) return fail(who + ": added node '" + a.id + "' has the id of a node the prefab already has");
        if (find_indexed(target, index, a.parent) == nullptr) return fail(who + ": added node '" + a.id + "': parent '" + a.parent + "' is not a node");
        ResolvedNode n;
        n.path = a.id;
        n.parent_path = a.parent;
        n.id = a.id;
        n.name = a.name;
        n.components = a.components;
        n.origin = who;
        if (auto ok = check_component_bodies(n.components, who + ": added node '" + a.id + "'"); !ok) return fail(ok.error().message);
        index.emplace(n.path, target.nodes.size());
        target.nodes.push_back(std::move(n));
        if (target.nodes.size() > k_max_nodes) return fail(who + ": the resolved prefab has more than " + std::to_string(k_max_nodes) + " nodes (adding '" + a.id + "')");
    }
    order_parents_first(target);
    return {};
}

std::expected<ResolvedPrefab, core::Error> resolve_prefab(const PrefabRef& root, const Patch& patch, const PrefabLoader& load) {
    ResolvedPrefab sink;
    Context        ctx{load, {}, {}, {}, &sink, {}, 0};
    auto           r = resolve_ref(root, ctx);
    if (!r) return std::unexpected(r.error());
    if (!patch.empty()) {
        if (auto ok = apply_patch(*r, patch, "the instance of " + label_of(root)); !ok) return std::unexpected(ok.error());
    }
    r->chain = std::move(sink.chain);
    // A diagnostic list that starts with what nested resolution found.
    std::string hashed;
    for (const ChainEntry& c : r->chain) hashed += c.ref.guid + ":" + std::to_string(c.content_hash) + ";";
    r->hash = core::xxhash64(std::as_bytes(std::span<const char>(hashed.data(), hashed.size())));
    return r;
}

std::expected<ResolvedPrefab, core::Error> resolve_prefab(const PrefabRef& root, const PrefabLoader& load) {
    return resolve_prefab(root, Patch{}, load);
}

} // namespace engine::prefab
