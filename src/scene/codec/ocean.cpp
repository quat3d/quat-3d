// Codec component `ocean`: the scene's FFT ocean (ROADMAP R16.1), one per
// scene. Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/ocean.hpp"
#include "engine/water/ocean_spectrum.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::JsonFields;

void decode_ocean(JsonFields& f, Ocean& o) {
    f.boolean("enabled", o.enabled);
    f.boolean("wind_from_weather", o.wind_from_weather);
    f.number("wind_speed", o.wind_speed, 0.0F, 40.0F);
    f.number("wind_dir_deg", o.wind_dir_deg, -360.0F, 360.0F);
    f.number("fetch_km", o.fetch_km, 0.1F, 2000.0F);
    f.number("depth_m", o.depth_m, 0.5F, 10000.0F);
    f.number("peak_enhancement", o.peak_enhancement, 1.0F, 7.0F);
    f.number("swell", o.swell, 0.0F, 1.0F);
    f.number("amplitude", o.amplitude, 0.0F, 4.0F);
    f.number("choppiness", o.choppiness, 0.0F, 2.0F);
    f.integer("seed", o.seed, 0, 0x7FFFFFFF);
    f.integer("resolution", o.resolution, water::k_ocean_min_resolution, water::k_ocean_max_resolution);
    if (f.has("resolution") && (o.resolution & (o.resolution - 1)) != 0) {
        f.fail("resolution", "expected a power of two (64, 128 or 256)");
    }
    f.vec3("cascade_m", o.cascade_m);
    f.color3("absorption", o.absorption, 10.0F);
    f.color3("scattering", o.scattering, 10.0F);
    f.number("subsurface", o.subsurface, 0.0F, 4.0F);
    f.number("foam", o.foam, 0.0F, 4.0F);
    f.number("foam_decay_s", o.foam_decay_s, 0.05F, 30.0F);
    f.number("wake_foam", o.wake_foam, 0.0F, 4.0F);
    f.number("roughness", o.roughness, 0.0F, 0.5F);
    f.number("density_kg_m3", o.density_kg_m3, 1.0F, 5000.0F);
    f.integer("physics_cascades", o.physics_cascades, 1, water::k_ocean_cascades);
    if (f.has("cascade_m") || f.has("resolution")) {
        water::OceanCascadeLayout layout;
        layout.resolution = o.resolution;
        layout.patch_m = {o.cascade_m.x, o.cascade_m.y, o.cascade_m.z};
        if (!water::valid_layout(layout)) {
            f.fail(f.has("cascade_m") ? "cascade_m" : "resolution",
                   "cascades must shrink (each at most resolution / 12 times the next) and be "
                   "positive; e.g. [500, 85, 15] at 256");
        }
    }
}

} // namespace

std::expected<void, core::Error> register_ocean(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "ocean",
                         .summary = "The scene's FFT ocean (one per scene): sea level at the entity's "
                                    "height, JONSWAP sea state, water look and buoyancy density",
                         .addable = true,
                         .writable = true,
                         .order = 1960,
                         // Its wind can follow the weather's.
                         .after = {"weather"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const Ocean& o = r.get<Ocean>(e);
        return json({{"enabled", o.enabled},
                     {"wind_from_weather", o.wind_from_weather},
                     {"wind_speed", o.wind_speed},
                     {"wind_dir_deg", o.wind_dir_deg},
                     {"fetch_km", o.fetch_km},
                     {"depth_m", o.depth_m},
                     {"peak_enhancement", o.peak_enhancement},
                     {"swell", o.swell},
                     {"amplitude", o.amplitude},
                     {"choppiness", o.choppiness},
                     {"seed", o.seed},
                     {"resolution", o.resolution},
                     {"cascade_m", vec3_json(o.cascade_m)},
                     {"absorption", vec3_json(o.absorption)},
                     {"scattering", vec3_json(o.scattering)},
                     {"subsurface", o.subsurface},
                     {"foam", o.foam},
                     {"foam_decay_s", o.foam_decay_s},
                     {"wake_foam", o.wake_foam},
                     {"roughness", o.roughness},
                     {"density_kg_m3", o.density_kg_m3},
                     {"physics_cascades", o.physics_cascades}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        // One ocean per scene: a second entity cannot take the component.
        if (const entt::entity owner = find_ocean(r); owner != entt::null && owner != e) {
            return std::unexpected(core::Error{
                "ocean: the scene already has its ocean on entity " +
                std::to_string(entt::to_integral(owner)) + " (edit that one, or remove it first)"});
        }
        return merge<Ocean>(r, e, v, "ocean", strict, decode_ocean);
    };
    return registry.add(typed_codec<Ocean>(std::move(codec)));
}

} // namespace engine::scene::codec
