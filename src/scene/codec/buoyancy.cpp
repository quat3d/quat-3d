// Codec component `buoyancy`: floats a rigid body on the scene's ocean
// (ROADMAP R16.1; hull buoyancy R16.2). Registered by the generated engine_components.cpp (ROADMAP
// S9); see include/engine/scene/component_registry.hpp and
// src/scene/codec/README.md.

#include <expected>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/ocean.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::EnumName;
using core::JsonFields;

constexpr EnumName<BuoyancyHull> k_hulls[] = {{"collider", BuoyancyHull::collider},
                                              {"box", BuoyancyHull::box}};

} // namespace

std::expected<void, core::Error> register_buoyancy(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "buoyancy",
                         .summary = "Floats the entity's rigid body on the ocean: hull (collider or "
                                    "box), resolution, hydrostatic scale, drag through the waves, "
                                    "slamming and added mass",
                         .addable = true,
                         .writable = true,
                         .order = 1970,
                         .after = {"rigidbody", "ocean"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const Buoyancy& b = r.get<Buoyancy>(e);
        return json({{"hull", enum_name(k_hulls, b.hull)},
                     {"half_extents", vec3_json(b.half_extents)},
                     {"resolution_m", b.resolution_m},
                     {"volume_scale", b.volume_scale},
                     {"pressure_drag", b.pressure_drag},
                     {"suction_drag", b.suction_drag},
                     {"skin_friction", b.skin_friction},
                     {"added_mass", b.added_mass},
                     {"linear_drag", b.linear_drag},
                     {"angular_drag", b.angular_drag},
                     {"wave_relative", b.wave_relative},
                     {"slamming", b.slamming},
                     {"slam_accel_max", b.slam_accel_max}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        return merge<Buoyancy>(r, e, v, "buoyancy", strict, [](JsonFields& f, Buoyancy& b) {
            // An R16.1 scene (its encoder always wrote `samples` and `drag`)
            // floated the box `half_extents`, independent of the collider.
            if (!f.has("hull") && (f.has("samples") || f.has("drag"))) b.hull = BuoyancyHull::box;
            f.enumeration("hull", b.hull, k_hulls);
            f.vec3("half_extents", b.half_extents);
            if (f.has("half_extents") && (b.half_extents.x <= 0.0F || b.half_extents.y <= 0.0F ||
                                          b.half_extents.z <= 0.0F || b.half_extents.x > 500.0F ||
                                          b.half_extents.y > 500.0F || b.half_extents.z > 500.0F)) {
                f.fail("half_extents", "expected each half extent in (0, 500] m");
            }
            f.number("resolution_m", b.resolution_m, 0.02F, 50.0F);
            f.number("volume_scale", b.volume_scale, 0.0F, 4.0F);
            f.number("pressure_drag", b.pressure_drag, 0.0F, 10.0F);
            f.number("suction_drag", b.suction_drag, 0.0F, 10.0F);
            f.number("skin_friction", b.skin_friction, 0.0F, 10.0F);
            f.number("added_mass", b.added_mass, 0.0F, 2.0F);
            // R16.1 scenes: `drag` was the linear drag; `samples` (cells per
            // axis of the old box-cell estimate) is read and ignored. Neither
            // is written back.
            f.number("drag", b.linear_drag, 0.0F, 50.0F);
            int legacy_samples = 4;
            f.integer("samples", legacy_samples, 1, 8);
            f.number("linear_drag", b.linear_drag, 0.0F, 50.0F);
            f.number("angular_drag", b.angular_drag, 0.0F, 50.0F);
            f.boolean("wave_relative", b.wave_relative);
            f.number("slamming", b.slamming, 0.0F, 4.0F);
            f.number("slam_accel_max", b.slam_accel_max, 1.0F, 10000.0F);
        });
    };
    return registry.add(typed_codec<Buoyancy>(std::move(codec)));
}

} // namespace engine::scene::codec
