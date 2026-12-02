// terrain.texture_sets (issue #295): the texture sets a terrain material
// layer can name — the built-in sets and the project's texture-set folders —
// with each project set's cooked state.

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/terrain/material.hpp"
#include "engine/terrain/texture_set.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

RpcResult terrain_texture_sets(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    Json builtin = Json::array();
    for (const std::string_view n : terrain::texture_set_names) builtin.push_back(std::string(n));
    Json project = Json::array();
    if (ctx.services.project_root) {
        for (const std::string& name : terrain::find_project_texture_sets(ctx.services.project_root())) {
            project.push_back(texture_set_json(ctx, name));
        }
    }
    return Json{{"builtin", std::move(builtin)}, {"project", std::move(project)}};
}

} // namespace

void register_terrain_texture_set_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("terrain.texture_sets",
                      "Texture sets a terrain material layer's `texture` can name: {builtin:[names], "
                      "project:[{name, state: cooked|stale|uncooked, error?}]} (project folders "
                      "holding terrain_set.json, cooked maps, or albedo and normal images).",
                      [ctx](const Json& p) { return terrain_texture_sets(*ctx, p); });
}

} // namespace engine::remote::world
