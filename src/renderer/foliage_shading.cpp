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

float foliage_canopy_pack(float sigma) {
    return 1.0F - std::sqrt(std::clamp(clean(sigma) / k_max_canopy_extinction, 0.0F, 1.0F));
}

float foliage_canopy_unpack(float alpha) {
    const float s = 1.0F - std::clamp(clean(alpha), 0.0F, 1.0F);
    return s * s * k_max_canopy_extinction;
}

} // namespace engine::renderer
