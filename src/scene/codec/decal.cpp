// Codec component `decal`: a deferred box-projected decal (ROADMAP R24.1).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.
// The entity's Transform places the unit box (its scale is the decal's size
// in metres); DecalPass projects it onto the GBuffer (decal_apply.slang).

#include <array>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/decal.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::JsonFields;

struct ChannelName {
    std::string_view name;
    std::uint32_t    bit;
};
constexpr std::array<ChannelName, 5> k_channels{{{"albedo", decal_albedo},
                                                  {"normal", decal_normal},
                                                  {"roughness", decal_roughness},
                                                  {"metallic", decal_metallic},
                                                  {"emissive", decal_emissive}}};

// Fade distances beyond this are as good as none.
constexpr float k_max_fade_m = 100000.0F;
constexpr std::int64_t k_max_sort_order = 1000000;

[[nodiscard]] json channels_json(std::uint32_t channels) {
    json out = json::array();
    for (const ChannelName& c : k_channels) {
        if ((channels & c.bit) != 0U) out.push_back(c.name);
    }
    return out;
}

// `channels`: an array of channel names (any order, no repeats).
void read_channels(JsonFields& f, std::uint32_t& out) {
    f.known({"channels"});
    const json* v = f.raw("channels");
    if (v == nullptr || v->is_null()) return;
    const std::string expected = "expected an array of albedo, normal, roughness, metallic, emissive";
    if (!v->is_array() || v->size() > k_channels.size()) {
        f.fail("channels", expected);
        return;
    }
    std::uint32_t bits = 0;
    for (const json& item : *v) {
        std::string name;
        std::uint32_t bit = 0;
        if (JsonFields::read_string(item, name)) {
            for (const ChannelName& c : k_channels) bit = c.name == name ? c.bit : bit;
        }
        if (bit == 0 || (bits & bit) != 0U) {
            f.fail("channels", expected + " (each once)");
            return;
        }
        bits |= bit;
    }
    out = bits;
}

} // namespace

std::expected<void, core::Error> register_decal(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "decal",
                         .summary = "Deferred box-projected decal placed and sized by the transform",
                         .addable = true,
                         .writable = true,
                         .order = 1980,
                         .after = {"transform"}};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        const Decal& d = r.get<Decal>(e);
        return json({{"albedo", asset_ref_json(d.albedo)},
                     {"normal_map", asset_ref_json(d.normal_map)},
                     {"orm", asset_ref_json(d.orm)},
                     {"color", vec3_json(glm::vec3(d.color))},
                     {"opacity", d.color.a},
                     {"roughness", d.roughness},
                     {"metallic", d.metallic},
                     {"normal_strength", d.normal_strength},
                     {"emissive_nits", vec3_json(d.emissive_nits)},
                     {"channels", channels_json(d.channels)},
                     {"angle_fade", {d.angle_fade_start, d.angle_fade_end}},
                     {"edge_fade", d.edge_fade},
                     {"sort_order", d.sort_order},
                     {"fade_distance", d.fade_distance},
                     {"fade_length", d.fade_length}});
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        constexpr std::string_view name = "decal";
        return merge<Decal>(r, e, v, name, strict, [](JsonFields& f, Decal& d) {
            for (const auto [key, path] : {std::pair<std::string_view, std::string*>{"albedo", &d.albedo},
                                           {"normal_map", &d.normal_map},
                                           {"orm", &d.orm}}) {
                std::string p = *path;
                asset_ref_field(f, key, p, k_max_asset_path, "decal." + std::string(key));
                check_project_path(f, key, p);
                if (f.ok()) *path = std::move(p);
            }
            glm::vec3 color(d.color);
            read_color3(f, "color", color);
            float opacity = d.color.a;
            f.number("opacity", opacity, 0.0F, 1.0F);
            d.color = glm::vec4(glm::clamp(color, glm::vec3(0.0F), glm::vec3(1.0F)), opacity);
            f.number("roughness", d.roughness, 0.0F, 1.0F)
                .number("metallic", d.metallic, 0.0F, 1.0F)
                .number("normal_strength", d.normal_strength, 0.0F, 4.0F);
            f.color3("emissive_nits", d.emissive_nits, 1.0e6F);
            read_channels(f, d.channels);
            glm::vec2 angles(d.angle_fade_start, d.angle_fade_end);
            read_range(f, "angle_fade", angles, 0.0F, 90.0F);
            d.angle_fade_start = angles.x;
            d.angle_fade_end = angles.y;
            f.number("edge_fade", d.edge_fade, 0.0F, 1.0F)
                .integer("sort_order", d.sort_order, -k_max_sort_order, k_max_sort_order)
                .number("fade_distance", d.fade_distance, 0.0F, k_max_fade_m)
                .number("fade_length", d.fade_length, 0.0F, k_max_fade_m);
        });
    };
    return registry.add(typed_codec<Decal>(std::move(codec)));
}

} // namespace engine::scene::codec
