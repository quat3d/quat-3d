// Codec component `fog_volume`: a local volume of fog (ROADMAP R13.3).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.
// The entity's Transform places the unit volume ([-1, 1]³ box or unit
// sphere); FogPass voxelises and lights it (lib/fog.slang).

#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/fog_volume.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::EnumName;
using core::JsonFields;

constexpr EnumName<FogVolumeShape> k_fog_volume_shapes[] = {
    {"box", FogVolumeShape::box}, {"ellipsoid", FogVolumeShape::ellipsoid}};

// Extinction above ~1 /m is a wall (visibility < 4 m); larger values only
// stress the froxel grid's integration.
constexpr float k_max_density = 1.0F;

} // namespace

std::expected<void, core::Error> register_fog_volume(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "fog_volume",
                         .summary = "Local fog volume (box or ellipsoid) placed by the transform",
                         .addable = true,
                         .writable = true,
                         .order = 1950};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const FogVolume& v = r.get<FogVolume>(e);
        return json({{"shape", enum_name(k_fog_volume_shapes, v.shape)},
                     {"density", v.density},
                     {"albedo", vec3_json(v.albedo)},
                     {"edge_fade", v.edge_fade},
                     {"height_falloff", v.height_falloff}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "fog_volume";
        return merge<FogVolume>(r, e, v, name, strict, [](JsonFields& f, FogVolume& fv) {
            f.enumeration("shape", fv.shape, k_fog_volume_shapes);
            f.number("density", fv.density, 0.0F, k_max_density);
            f.color3("albedo", fv.albedo);
            f.number("edge_fade", fv.edge_fade, 0.0F, 1.0F);
            f.number("height_falloff", fv.height_falloff, 0.0F, 20.0F);
        });
    };
    return registry.add(typed_codec<FogVolume>(std::move(codec)));
}

} // namespace engine::scene::codec
