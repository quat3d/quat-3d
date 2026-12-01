// ocean.get / ocean.set / ocean.height — the scene's FFT ocean (ROADMAP
// R16.1), through the control surface shared with the Lua `ocean` table
// (engine/scene/ocean_api.hpp).

#include <nlohmann/json.hpp>

#include "engine/scene/ocean_api.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

RpcResult ocean_get(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    return scene::ocean_report(ctx.scene->registry());
}

RpcResult ocean_set(Context& ctx, const Json& params) {
    if (auto ok = scene::set_ocean(*ctx.scene, params); !ok) return bad_params(ok.error().message);
    return scene::ocean_report(ctx.scene->registry());
}

RpcResult ocean_height(Context& ctx, const Json& params) {
    auto out = scene::ocean_heights(*ctx.scene, params);
    if (!out) return bad_params(out.error().message);
    return *out;
}

} // namespace

void register_ocean_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("ocean.get",
                      "The scene's ocean: its fields, sea_level, the wave clock time_s and the "
                      "resolved sea state (effective wind, significant_height_m, peak_period_s).",
                      [ctx](const Json& p) { return ocean_get(*ctx, p); });
    server.add_method("ocean.set",
                      "Set any ocean field (wind_from_weather, wind_speed, wind_dir_deg, fetch_km, "
                      "depth_m, peak_enhancement, swell, amplitude, choppiness, seed, resolution, "
                      "cascade_m, absorption, scattering, subsurface, foam, foam_decay_s, roughness, "
                      "density_kg_m3, physics_cascades, enabled) and sea_level; creates the ocean "
                      "when the scene has none. Returns ocean.get.",
                      [ctx](const Json& p) { return ocean_set(*ctx, p); });
    server.add_method("ocean.height",
                      "Water surface world y at {x, z}, or at {points: [[x, z], ...]} (at most "
                      "1024): what buoyancy floats on.",
                      [ctx](const Json& p) { return ocean_height(*ctx, p); });
}

} // namespace engine::remote::world
