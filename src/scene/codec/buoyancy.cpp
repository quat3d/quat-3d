// Codec component `buoyancy`: floats a rigid body on the scene's ocean
// (ROADMAP R16.1). Registered by the generated engine_components.cpp (ROADMAP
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
using core::JsonFields;

} // namespace

std::expected<void, core::Error> register_buoyancy(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "buoyancy",
                         .summary = "Floats the entity's rigid body on the ocean: hull box, sample "
                                    "cells per axis and drag",
                         .addable = true,
                         .writable = true,
                         .order = 1970,
                         .after = {"rigidbody", "ocean"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const Buoyancy& b = r.get<Buoyancy>(e);
        return json({{"half_extents", vec3_json(b.half_extents)},
                     {"samples", b.samples},
                     {"drag", b.drag},
                     {"volume_scale", b.volume_scale}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        return merge<Buoyancy>(r, e, v, "buoyancy", strict, [](JsonFields& f, Buoyancy& b) {
            f.vec3("half_extents", b.half_extents);
            if (f.has("half_extents") && (b.half_extents.x <= 0.0F || b.half_extents.y <= 0.0F ||
                                          b.half_extents.z <= 0.0F || b.half_extents.x > 500.0F ||
                                          b.half_extents.y > 500.0F || b.half_extents.z > 500.0F)) {
                f.fail("half_extents", "expected each half extent in (0, 500] m");
            }
            f.integer("samples", b.samples, 1, 8);
            f.number("drag", b.drag, 0.0F, 50.0F);
            f.number("volume_scale", b.volume_scale, 0.0F, 4.0F);
        });
    };
    return registry.add(typed_codec<Buoyancy>(std::move(codec)));
}

} // namespace engine::scene::codec
