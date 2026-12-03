// ocean.get / ocean.set / ocean.height / ocean.velocity / ocean.buoyancy —
// the scene's FFT ocean (ROADMAP R16.1), hull buoyancy (R16.2) and the
// waves' orbital velocity (R16.3), through the control surface shared with
// the Lua `ocean` table (engine/scene/ocean_api.hpp).

#include <string>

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

RpcResult ocean_buoyancy(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    auto out = scene::buoyancy_report(r, *e);
    if (!out) return bad_params("entity " + std::to_string(entt::to_integral(*e)) + ": " + out.error().message);
    (*out)["entity"] = entity_json(*e);
    return *out;
}

RpcResult ocean_height(Context& ctx, const Json& params) {
    auto out = scene::ocean_heights(*ctx.scene, params);
    if (!out) return bad_params(out.error().message);
    return *out;
}

RpcResult ocean_velocity(Context& ctx, const Json& params) {
    auto out = scene::ocean_velocities(*ctx.scene, params);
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
                      "cascade_m, absorption, scattering, subsurface, foam, foam_decay_s, wake_foam, roughness, "
                      "density_kg_m3, physics_cascades, enabled) and sea_level; creates the ocean "
                      "when the scene has none. Returns ocean.get.",
                      [ctx](const Json& p) { return ocean_set(*ctx, p); });
    server.add_method("ocean.height",
                      "Water surface world y at {x, z}, or at {points: [[x, z], ...]} (at most "
                      "1024): what buoyancy floats on.",
                      [ctx](const Json& p) { return ocean_height(*ctx, p); });
    server.add_method("ocean.velocity",
                      "The water's orbital velocity (m/s, world) at the surface over {x, z}, or at "
                      "{points: [[x, z], ...]} (at most 1024): what wave-relative buoyancy drags "
                      "through.",
                      [ctx](const Json& p) { return ocean_velocity(*ctx, p); });
    server.add_method("ocean.buoyancy",
                      "What the water did to an entity's buoyancy body at the last physics tick: "
                      "hull, submerged volume and fraction, wetted area, centre of buoyancy, "
                      "hydrostatic and drag forces, and the force and torque applied.",
                      [ctx](const Json& p) { return ocean_buoyancy(*ctx, p); });
}

} // namespace engine::remote::world
