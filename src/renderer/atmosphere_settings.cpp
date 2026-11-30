#include "engine/renderer/atmosphere_settings.hpp"

#include <algorithm>

namespace engine::renderer {

AtmosphereMediumGpu make_atmosphere_medium(const AtmosphereSettings& s) {
    // The settings table bounds these for user input; the clamps keep a
    // direct caller's values inside what the integrators handle (no zero
    // scale height, no negative coefficients, |g| < 1).
    const float rayleigh = std::max(s.rayleigh_density, 0.0F);
    const float mie = std::max(s.mie_density, 0.0F);
    const float ozone = std::max(s.ozone_density, 0.0F);
    AtmosphereMediumGpu m;
    m.rayleigh = glm::vec4(earth_rayleigh_scatter * rayleigh,
                           std::clamp(s.rayleigh_scale_height_km, 0.1F, 50.0F));
    m.mie = glm::vec4(earth_mie_scatter * mie, earth_mie_absorb * mie,
                      std::clamp(s.mie_scale_height_km, 0.05F, 20.0F),
                      std::clamp(s.mie_anisotropy, 0.0F, 0.95F));
    m.ozone = glm::vec4(earth_ozone_absorb * ozone, 0.0F);
    m.ground = glm::vec4(glm::clamp(glm::vec3(s.ground_albedo_r, s.ground_albedo_g, s.ground_albedo_b),
                                    glm::vec3(0.0F), glm::vec3(1.0F)),
                         0.0F);
    return m;
}

float atmosphere_camera_radius_km(const AtmosphereSettings& s, float camera_y_m) {
    const float altitude_km = (s.world_origin_altitude_m + camera_y_m) * 0.001F;
    return atmosphere_ground_radius_km +
           std::clamp(altitude_km, 0.001F,
                      atmosphere_top_radius_km - atmosphere_ground_radius_km - 0.01F);
}

} // namespace engine::renderer
