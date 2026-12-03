// Thick-canopy transmission — see include/engine/renderer/foliage_shading.hpp.

#include "engine/renderer/foliage_shading.hpp"

#include <algorithm>
#include <cmath>

namespace engine::renderer {

namespace {

float clean(float v) { return std::isfinite(v) ? std::max(v, 0.0F) : 0.0F; }

} // namespace

float foliage_canopy_transmittance(float thickness_m, float sigma) {
    return std::exp(-clean(sigma) * clean(thickness_m));
}

namespace {

constexpr float k_code_thin = 253.0F;  // sigma = 0
constexpr float k_code_steps = 125.0F; // code 128: the largest sigma

float alpha_code(float a) { return std::floor(std::clamp(clean(a), 0.0F, 1.0F) * 255.0F + 0.5F); }

} // namespace

float foliage_albedo_alpha(float sigma) {
    const float s = std::sqrt(std::clamp(clean(sigma) / k_max_canopy_extinction, 0.0F, 1.0F));
    const float code = k_code_thin - std::floor(k_code_steps * s + 0.5F);
    return (code + 0.25F) / 255.0F;
}

bool foliage_albedo_is_foliage(float alpha) { return alpha_code(alpha) < 255.0F; }

float foliage_canopy_unpack(float alpha) {
    const float code = std::min(alpha_code(alpha), k_code_thin);
    const float s = std::clamp((k_code_thin - code) / k_code_steps, 0.0F, 1.0F);
    return s * s * k_max_canopy_extinction;
}

} // namespace engine::renderer
