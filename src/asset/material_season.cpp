// Seasonal foliage — see include/engine/asset/material_season.hpp. Every
// operation here is mirrored in assets/shaders/lib/seasonal.slang.

#include "engine/asset/material_season.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/asset/material_asset.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/core/pcg.hpp"

namespace engine::asset {

namespace {

[[nodiscard]] float wrap01(float x) {
    if (!std::isfinite(x)) return 0.0F;
    const float f = x - std::floor(x);
    return f >= 1.0F ? 0.0F : f;
}

// Signed distance between two phases, in [-0.5, 0.5).
[[nodiscard]] float wrap_half(float x) { return wrap01(x + 0.5F) - 0.5F; }

// The ramp's four [r, g, b, density] keys; empty on success, else what is
// wrong and where (the first failing key and component).
[[nodiscard]] std::string read_ramp(const nlohmann::json* keys, std::array<glm::vec4, 4>& ramp) {
    if (keys == nullptr) return "missing: expected 4 keys (spring, summer, autumn, winter)";
    if (!keys->is_array()) return "expected an array of 4 keys (spring, summer, autumn, winter)";
    if (keys->size() != ramp.size()) {
        return "expected 4 keys (spring, summer, autumn, winter), got " + std::to_string(keys->size());
    }
    static constexpr std::array<const char*, 4> k_component{"r", "g", "b", "density"};
    for (std::size_t i = 0; i < ramp.size(); ++i) {
        const nlohmann::json& key = (*keys)[i];
        const std::string at = "[" + std::to_string(i) + "]";
        if (!key.is_array() || key.size() != 4) {
            return at + ": expected [r, g, b, density]";
        }
        for (std::size_t c = 0; c < 4; ++c) {
            const std::string where = at + "[" + std::to_string(c) + "] (" + k_component[c] + ")";
            float v = 0.0F;
            if (!core::JsonFields::read_float(key[c], v)) return where + ": expected a number";
            const float hi = c < 3 ? k_max_season_tint : 1.0F;
            if (!(v >= 0.0F && v <= hi)) {
                return where + ": " + key[c].dump() + " is outside [0, " + (c < 3 ? "8" : "1") + "]";
            }
            ramp[i][static_cast<glm::length_t>(c)] = v;
        }
    }
    return {};
}

} // namespace

std::array<float, 4> material_season_weights(float phase) {
    std::array<float, 4> w{};
    const float p = wrap01(phase);
    for (std::size_t i = 0; i < w.size(); ++i) {
        const float centre = 0.125F + 0.25F * static_cast<float>(i);
        const float d = std::abs(wrap_half(p - centre));
        if (d < 0.25F) {
            const float c = std::cos(2.0F * std::numbers::pi_v<float> * d);
            w[i] = c * c;
        }
    }
    return w;
}

float seasonal_instance_hash(glm::vec3 instance_origin) {
    // Centimetre cells. Inside the GPU the colour and shadow passes run this
    // on the same InstanceData, so they always agree. The CPU reference
    // agrees with the GPU only for origins away from a cell boundary: an
    // origin on a whole centimetre (0.0 included) can land in the
    // neighbouring cell after a last-bit difference in the transform.
    const glm::ivec3 cell = glm::ivec3(glm::floor(instance_origin * 100.0F));
    return core::unit_float(core::pcg3d(glm::uvec3(cell)).x);
}

float seasonal_instance_phase(float phase, float spread_years, float instance_hash) {
    return wrap01(phase + (instance_hash - 0.5F) * spread_years);
}

SeasonalLook seasonal_look(const PbrMaterialParams& params, float instance_phase) {
    const std::array<float, 4> w = material_season_weights(instance_phase);
    glm::vec4 key{0.0F};
    for (std::size_t i = 0; i < w.size(); ++i) key += w[i] * params.season_ramp[i];
    return {.tint = glm::max(glm::vec3(key), glm::vec3(0.0F)),
            .density = glm::clamp(key.w, 0.0F, 1.0F)};
}

float seasonal_leaf_hash(glm::vec3 object_pos, float instance_hash) {
    const glm::ivec3 cell = glm::ivec3(glm::floor(object_pos / k_leaf_cell_m));
    const std::uint32_t salt = std::bit_cast<std::uint32_t>(instance_hash);
    return core::unit_float(core::pcg3d(glm::uvec3(cell) ^ glm::uvec3(salt, salt >> 8U, salt >> 16U)).x);
}

bool seasonal_leaf_kept(float density, glm::vec3 object_pos, float instance_hash) {
    return seasonal_leaf_hash(object_pos, instance_hash) < density;
}

bool material_is_seasonal(const MaterialAsset& material) {
    return (material.params.flags & material_seasonal) != 0 && material.shader.empty();
}

std::expected<bool, core::Error> apply_season_extras(std::string_view extras_json,
                                                     PbrMaterialParams& params) {
    if (extras_json.empty()) return false;
    const nlohmann::json extras = nlohmann::json::parse(extras_json, nullptr, false);
    if (extras.is_discarded() || !extras.is_object()) {
        return std::unexpected(core::Error{"material extras: not a JSON object"});
    }
    const auto block = extras.find(k_season_extras_key);
    if (block == extras.end()) return false;
    const std::string context = "extras." + std::string(k_season_extras_key);
    if (!block->is_object()) return std::unexpected(core::Error{context + ": expected an object"});

    core::JsonFields f(*block, context);
    std::array<glm::vec4, 4> ramp{};
    if (const std::string error = read_ramp(f.raw("ramp"), ramp); !error.empty()) {
        f.fail("ramp", error);
    }
    float spread = 0.0F;
    f.number("spread_years", spread, 0.0F, k_max_season_spread);
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    params.season_ramp = ramp;
    params.season = glm::vec4(spread, 0.0F, 0.0F, 0.0F);
    params.flags |= material_seasonal;
    return true;
}

} // namespace engine::asset
