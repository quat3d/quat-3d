// prefab.read and prefab.create_variant (ROADMAP E3.1, docs/design/prefabs.md §8): read a
// prefab document (and optionally its resolved, flattened nodes), and derive a variant of a
// prefab. The logic is engine/prefab/prefab_api.hpp, shared with the Lua `prefabs` table;
// this file only maps its errors to RPC codes.

#include "engine/prefab/prefab_api.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] std::unexpected<RpcError> rpc_error(const asset_db::ApiError& e) {
    using Kind = asset_db::ApiError::Kind;
    switch (e.kind) {
    case Kind::invalid_params: return rpc_fail(rpc_code::invalid_params, e.message);
    case Kind::not_found: return rpc_fail(rpc_code::not_found, e.message);
    case Kind::failed: break;
    }
    return rpc_fail(rpc_code::failed, e.message);
}

using ProjectApi = std::expected<Json, asset_db::ApiError> (*)(const std::filesystem::path&, const Json&);

[[nodiscard]] RpcResult call(Context& ctx, ProjectApi api, const Json& params) {
    if (!ctx.services.project_root) return unavailable("project file access");
    auto out = api(ctx.services.project_root(), params);
    if (!out) return rpc_error(out.error());
    return std::move(*out);
}

} // namespace

void register_prefab_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("prefab.read",
                      "Reads a prefab: {prefab: path | \"guid:<hex>\" | {guid, path}, resolved? = false} -> "
                      "{guid, path, variant, document, base?, chain: [{guid, path}], diagnostics?, resolved?: "
                      "{nodes: [{path, parent?, name, components, origin}], node_count, hash}}. `document` is the "
                      "file as written (nodes with ids, or a variant's base and patch); `resolved` flattens nested "
                      "prefabs and variant bases into one node list (the root's path is \"\", a child's its id, "
                      "a node inside a nested prefab \"<instance id>/<inner id>\"). Read-only.",
                      [ctx](const Json& p) { return call(*ctx, &prefab::prefab_read_call, p); });
    server.add_method("prefab.create_variant",
                      "Derives a variant of a prefab: {base, path, overrides?: {overrides?, added?, removed?}} -> "
                      "{guid, path, base}. Writes <path> (a *.prefab.json under assets that must not exist) with a "
                      ".meta; overrides is keyed by node path (\"\" is the root): {name?, set: {component: "
                      "{field: value}}, add: {component: {...}}, remove: [component], parent?}; added is "
                      "[{id (8 hex), parent (node path), name, components}], removed is [node path]. The patch "
                      "is checked by resolving the variant first: nothing is written for one that does not apply. "
                      "Arrays in `set` replace the base's array whole.",
                      [ctx](const Json& p) { return call(*ctx, &prefab::prefab_create_variant_call, p); });
}

} // namespace engine::remote::world
