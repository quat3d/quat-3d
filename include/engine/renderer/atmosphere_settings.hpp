#pragma once

// The atmosphere's medium and the camera's place in it (ROADMAP R27.4): the
// `atmosphere` render settings. One authoritative POD drives every
// atmosphere LUT (transmittance, multiple scattering, sky view) and the
// aerial perspective volume, so the sky, the sun's colour and the haze over
// distant terrain change together.
//
// Coefficients follow Hillaire 2020 ("A Scalable and Production Ready Sky
// and Atmosphere Rendering Technique", EGSR; Earth values of its table 1,
// from Bruneton & Neyret 2008): settings scale Earth's Rayleigh, Mie and
// ozone coefficients and set the exponential profiles' scale heights.

#include <glm/glm.hpp>

namespace engine::renderer {

// Earth (per km at the ground; lib/atmosphere.slang mirrors these).
inline constexpr glm::vec3 earth_rayleigh_scatter{0.005802F, 0.013558F, 0.033100F};
inline constexpr float     earth_mie_scatter = 0.003996F;
inline constexpr float     earth_mie_absorb = 0.004440F;
inline constexpr glm::vec3 earth_ozone_absorb{0.000650F, 0.001881F, 0.000085F};
// Grey-green terrestrial albedo (lib/atmosphere.slang ATMOS_GROUND_ALBEDO).
inline constexpr glm::vec3 earth_ground_albedo{0.24F, 0.25F, 0.21F};
inline constexpr float     atmosphere_ground_radius_km = 6360.0F;
inline constexpr float     atmosphere_top_radius_km = 6460.0F;

struct AtmosphereSettings {
    bool  aerial_perspective = true;     // haze over opaque, transparent and cloud surfaces
    float rayleigh_density = 1.0F;       // x Earth's molecular scattering (bluer, deeper haze > 1)
    float rayleigh_scale_height_km = 8.0F;
    float mie_density = 1.0F;            // x Earth's aerosols: turbidity (whiter, hazier > 1)
    float mie_scale_height_km = 1.2F;
    float mie_anisotropy = 0.8F;         // Cornette-Shanks g: the glow around the sun
    float ozone_density = 1.0F;          // x Earth's ozone (twilight blue)
    // The planet surface's albedo: the multiple-scattering LUT's ground
    // bounce and the land below the horizon past the rendered terrain (UE's
    // SkyAtmosphere "ground albedo"). Match it to the far terrain's average.
    float ground_albedo_r = 0.24F; // earth_ground_albedo
    float ground_albedo_g = 0.25F;
    float ground_albedo_b = 0.21F;
    // Altitude of the world origin (y = 0) above the planet's ground: the
    // camera's altitude in the atmosphere is this plus its world height.
    float world_origin_altitude_m = 200.0F;
};

// lib/atmosphere.slang AtmosphereMedium (std140, push constants, 64 bytes).
struct AtmosphereMediumGpu {
    glm::vec4 rayleigh{0.0F}; // rgb scattering /km, w scale height km
    glm::vec4 mie{0.0F};      // x scattering, y absorption /km, z scale height km, w phase g
    glm::vec4 ozone{0.0F};    // rgb absorption /km, w unused
    glm::vec4 ground{0.0F};   // rgb surface albedo, w unused
    friend bool operator==(const AtmosphereMediumGpu&, const AtmosphereMediumGpu&) = default;
};
static_assert(sizeof(AtmosphereMediumGpu) == 64, "must match lib/atmosphere.slang");

// The GPU medium of `s` (values clamped to what the integrators handle).
[[nodiscard]] AtmosphereMediumGpu make_atmosphere_medium(const AtmosphereSettings& s);

// Distance (km) from the planet's centre of a camera at world height
// `camera_y_m`, kept inside the atmosphere (at least 1 m above the ground).
[[nodiscard]] float atmosphere_camera_radius_km(const AtmosphereSettings& s, float camera_y_m);

} // namespace engine::renderer
