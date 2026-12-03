// Foliage materials — see include/engine/asset/material_foliage.hpp.

#include "engine/asset/material_foliage.hpp"

#include <string>

#include <nlohmann/json.hpp>

#include "engine/asset/material_asset.hpp"
#include "engine/core/json_fields.hpp"

namespace engine::asset {

bool material_is_foliage(const PbrMaterialParams& params) {
    return (params.flags & material_foliage) != 0;
}

bool material_is_foliage(const MaterialAsset& material) {
    return material_is_foliage(material.params);
}

void make_foliage(PbrMaterialParams& params) {
    if (material_is_foliage(params)) return;
    params.flags |= material_foliage;
    params.foliage.x = k_default_foliage_scatter;
    params.foliage.y = k_default_foliage_wrap;
}

renderer::FoliageWindSettings foliage_wind_settings(const PbrMaterialParams& params) {
    renderer::FoliageWindSettings s;
    if (!material_is_foliage(params)) return s;
    s.bend = params.foliage_wind.x;
    s.branch = params.foliage_wind.y;
    s.sway = params.foliage_wind.z;
    s.frequency_hz = params.foliage_wind.w;
    s.flutter = params.foliage.z;
    s.flutter_hz = params.foliage.w;
    return s;
}

std::expected<bool, core::Error> apply_foliage_extras(std::string_view extras_json,
                                                      PbrMaterialParams& params) {
    if (extras_json.empty()) return false;
    const nlohmann::json extras = nlohmann::json::parse(extras_json, nullptr, false);
    if (extras.is_discarded() || !extras.is_object()) {
        return std::unexpected(core::Error{"material extras: not a JSON object"});
    }
    const auto block = extras.find(k_foliage_extras_key);
    if (block == extras.end()) return false;
    const std::string context = "extras." + std::string(k_foliage_extras_key);
    if (!block->is_object()) return std::unexpected(core::Error{context + ": expected an object"});

    PbrMaterialParams out = params;
    out.flags |= material_foliage;
    out.foliage = glm::vec4(k_default_foliage_scatter, k_default_foliage_wrap, 0.0F,
                            out.foliage.w > 0.0F ? out.foliage.w : 1.5F);
    out.foliage_wind = glm::vec4(0.0F, 0.0F, 0.0F, 0.4F);
    out.foliage_canopy = glm::vec4(0.0F);

    core::JsonFields f(*block, context);
    f.number("transmission", out.diffuse_transmission, 0.0F, 1.0F);
    f.number("scatter", out.foliage.x, 0.0F, k_max_foliage_scatter);
    f.number("wrap", out.foliage.y, 0.0F, 1.0F);
    f.number("flutter", out.foliage.z, 0.0F, 1.0F);
    f.number("flutter_hz", out.foliage.w, 0.0F, 10.0F);
    f.number("canopy_extinction", out.foliage_canopy.x, 0.0F, renderer::k_max_canopy_extinction);
    if (const nlohmann::json* wind = f.raw("wind"); wind != nullptr) {
        core::JsonFields w(*wind, context + ".wind");
        w.number("bend", out.foliage_wind.x, 0.0F, 1.0F);
        w.number("branch", out.foliage_wind.y, 0.0F, 2.0F);
        w.number("sway", out.foliage_wind.z, 0.0F, 1.0F);
        w.number("frequency_hz", out.foliage_wind.w, 0.05F, 5.0F);
        if (auto ok = w.finish(); !ok) return std::unexpected(ok.error());
    }
    f.known({"wind"});
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    params = out;
    return true;
}

} // namespace engine::asset
