// Codec component `spline`: control points (+ width / height / tags), kind,
// closed, ground following and curve network (ROADMAP G18.1). The field codec
// itself is component_json_spline.cpp (the remote API reads points with it).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <expected>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/spline.hpp"
#include "scene/component_json_internal.hpp"
#include "scene/component_json_spline.hpp"

namespace engine::scene::codec {

std::expected<void, core::Error> register_spline(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "spline",
                         .summary = "Curve through control points (centripetal Catmull-Rom, cubic Bezier or polyline) "
                                    "with per-point width / height / tags, optionally draped on the ground and joined "
                                    "into a curve network",
                         .addable = true,
                         .writable = true,
                         .order = 2850};
    // The derived SplineCache goes with the component.
    codec.remove = [](entt::registry& r, entt::entity e) {
        r.remove<SplineCache>(e);
        return r.remove<Spline>(e) > 0;
    };
    return registry.add(detail::field_codec<Spline>(std::move(codec), detail::encode_spline, detail::decode_spline));
}

} // namespace engine::scene::codec
