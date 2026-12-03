// Project terrain texture sets in remote requests (issue #295): the checks
// terrain.set runs on a material's layers, and the state report of
// terrain.texture_sets.

#include <string>

#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/terrain/material.hpp"
#include "engine/terrain/texture_set.hpp"
#include "internal.hpp"

namespace engine::remote::world {

Json texture_set_json(const Context& ctx, const std::string& name) {
    Json out{{"name", name}, {"builtin", terrain::is_builtin_texture_set(name)}};
    if (terrain::is_builtin_texture_set(name) || !ctx.services.project_root) return out;
    auto dir = core::confine_to_root(ctx.services.project_root(), name);
    if (!dir) {
        out["state"] = "missing";
        out["error"] = dir.error().message;
        return out;
    }
    // The set's files are read through the confined walk from the project
    // root; `name` is a validated project-relative folder (#434).
    const core::ConfinedRoot set{ctx.services.project_root(), name};
    const terrain::TextureSetState state = terrain::texture_set_state(set);
    out["state"] = std::string(terrain::to_string(state));
    if (state != terrain::TextureSetState::cooked && state != terrain::TextureSetState::missing) {
        if (auto found = terrain::find_texture_set_sources(set, name); !found) {
            out["error"] = found.error().message;
        }
    }
    return out;
}

std::expected<void, RpcError> check_material_texture_sets(const Context& ctx,
                                                          const terrain::TerrainMaterial& m) {
    for (std::size_t i = 0; i < m.layers.size(); ++i) {
        const std::string& name = m.layers[i].texture_set;
        if (!terrain::is_project_texture_set(name)) continue;
        const std::string where = "material.layers[" + std::to_string(i) + "].texture: ";
        if (!ctx.services.project_root) return unavailable("project texture sets");
        auto dir = core::confine_to_root(ctx.services.project_root(), name);
        if (!dir) return bad_params(where + "'" + name + "': " + dir.error().message);
        const core::ConfinedRoot set{ctx.services.project_root(), name};
        const terrain::TextureSetState state = terrain::texture_set_state(set);
        if (state == terrain::TextureSetState::missing) {
            return bad_params(where + "no folder '" + name +
                              "' in the project (import or copy the texture set there first)");
        }
        if (state == terrain::TextureSetState::cooked) continue;
        // Uncooked or stale: the sources must make a valid set (the renderer
        // draws the layer untextured until `quat-cook --terrain-set` runs).
        if (auto found = terrain::find_texture_set_sources(set, name); !found) {
            return bad_params(where + found.error().message);
        }
    }
    return {};
}

} // namespace engine::remote::world
