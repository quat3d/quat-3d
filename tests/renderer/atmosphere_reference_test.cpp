// The atmosphere's CPU reference (R27.4, atmosphere_reference.hpp): the
// aerial perspective integration's invariants (transmittance in [0, 1] and
// monotonic, in-scattering monotonic), closed forms it must reproduce, the
// discretisation the GPU uses against a converged integration, the exact
// height-fog optical depth against quadrature, and the settings -> medium
// mapping.

#include <cmath>
#include <numbers>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/aerial_perspective_pass.hpp"
#include "engine/renderer/atmosphere_reference.hpp"
#include "engine/renderer/atmosphere_settings.hpp"

namespace {

namespace r = engine::renderer;
namespace ref = engine::renderer::atmosphere_ref;

// A frame for a camera `altitude_m` above the planet (world y 0 at the
// ground), the sun `sun_elev_deg` up, optionally with height fog.
r::ApFrameGpu make_frame(float altitude_m, float sun_elev_deg, float fog_density = 0.0F,
                         float fog_start_m = 0.0F) {
    r::AerialPerspectiveInputs in;
    r::AtmosphereSettings s;
    s.world_origin_altitude_m = 0.0F;
    in.medium = r::make_atmosphere_medium(s);
    in.camera_radius_km = r::atmosphere_camera_radius_km(s, altitude_m);
    in.camera_y_m = altitude_m;
    const float e = glm::radians(sun_elev_deg);
    in.sun_to = glm::vec3(std::cos(e), std::sin(e), 0.0F);
    in.sun_irradiance = 1.0F;
    in.fog_extinction = fog_density;
    in.fog_height_falloff = 0.002F;
    in.fog_base_height_m = 300.0F;
    in.fog_anisotropy = 0.6F;
    in.fog_albedo = glm::vec3(0.9F);
    in.fog_start_m = fog_start_m;
    in.fog_sun_radiance = glm::vec3(1.0F);
    in.fog_ambient = glm::vec3(0.05F);
    in.sky_scale = 1.0F;
    return r::make_ap_frame(in);
}

glm::vec3 direction(float azimuth_deg, float elevation_deg) {
    const float a = glm::radians(azimuth_deg);
    const float e = glm::radians(elevation_deg);
    return {std::cos(e) * std::cos(a), std::sin(e), std::cos(e) * std::sin(a)};
}

float max_component(const glm::vec3& v) { return glm::max(v.x, glm::max(v.y, v.z)); }

} // namespace

// Transmittance stays in [0, 1] and never increases with distance; the
// in-scattered light never decreases (every source term is >= 0). Rays from
// the ground and from 3 km, up, level and down at the ground, with and
// without fog, at noon and at sunset.
TEST(AtmosphereReference, TransmittanceIsBoundedAndMonotonic) {
    const ref::LightField light = ref::analytic_light_field(make_frame(0.0F, 45.0F).medium);
    for (const float altitude : {2.0F, 3000.0F}) {
        for (const float sun : {45.0F, 2.0F}) {
            for (const float fog : {0.0F, 0.001F}) {
                const r::ApFrameGpu f = make_frame(altitude, sun, fog);
                for (const float elev : {30.0F, 0.0F, -5.0F, -30.0F}) {
                    for (const float az : {0.0F, 90.0F, 180.0F}) {
                        const auto col = ref::integrate_column(f, direction(az, elev), light, 2);
                        ASSERT_EQ(col.size(), r::aerial_perspective_slices);
                        glm::vec3 prev_t(1.0F);
                        glm::vec3 prev_l(0.0F);
                        for (const ref::ApValue& v : col) {
                            for (int c = 0; c < 3; ++c) {
                                EXPECT_GE(v.transmittance[c], 0.0F);
                                EXPECT_LE(v.transmittance[c], prev_t[c] + 1e-6F);
                                EXPECT_GE(v.luminance[c], prev_l[c] - 1e-7F);
                            }
                            prev_t = v.transmittance;
                            prev_l = v.luminance;
                        }
                        // Some air is always crossed by 96 km.
                        EXPECT_LT(col.back().transmittance.b, 1.0F);
                    }
                }
            }
        }
    }
}

// A uniform, purely scattering, isotropic fog lit by a unit beam that is not
// attenuated on its way in: L(t) = albedo / (4 pi) (1 - e^{-sigma t}) and
// T(t) = e^{-sigma t} exactly (the energy-conserving step is exact for a
// constant medium and source; Hillaire 2015).
TEST(AtmosphereReference, UniformFogMatchesTheClosedForm) {
    r::ApFrameGpu f = make_frame(500.0F, 45.0F, 0.0F);
    f.medium = {};                                // no air
    f.height_fog = {2e-4F, 0.0F, 1.0e6F, 0.0F};   // 0.2 /km everywhere, isotropic
    f.view.w = 1.0F;
    f.fog_ambient = glm::vec4(0.0F);
    f.fog_albedo = glm::vec4(0.8F);
    ref::LightField light;
    light.transmittance = [](float, float) { return glm::vec3(1.0F); };
    light.multiscatter = [](float, float) { return glm::vec3(0.0F); };
    const auto col = ref::integrate_column(f, direction(10.0F, -2.0F), light, 2);
    const float sigma_km = 0.2F;
    for (std::uint32_t k = 0; k < col.size(); ++k) {
        const float t = ref::ap_depth_km((static_cast<float>(k) + 0.5F) / static_cast<float>(col.size()));
        const float trans = std::exp(-sigma_km * t);
        const float lum = 0.8F / (4.0F * std::numbers::pi_v<float>) * (1.0F - trans);
        EXPECT_NEAR(col[k].transmittance.g, trans, 1e-5F) << "slice " << k;
        EXPECT_NEAR(col[k].luminance.g, lum, 1e-5F) << "slice " << k;
    }
}

// The fog begins at its start distance (where the froxel grid ends): no
// distance is fogged twice, and nearer slices hold the air alone.
TEST(AtmosphereReference, FogBeginsAtItsStartDistance) {
    const r::ApFrameGpu air = make_frame(400.0F, 30.0F, 0.0F);
    const r::ApFrameGpu fog = make_frame(400.0F, 30.0F, 0.002F, 5000.0F);
    const ref::LightField light = ref::analytic_light_field(air.medium);
    const glm::vec3 dir = direction(0.0F, -1.0F);
    const auto a = ref::integrate_column(air, dir, light, 2);
    const auto b = ref::integrate_column(fog, dir, light, 2);
    for (std::uint32_t k = 0; k < a.size(); ++k) {
        const float t_m =
            1000.0F * ref::ap_depth_km((static_cast<float>(k) + 0.5F) / static_cast<float>(a.size()));
        if (t_m < 5000.0F) {
            EXPECT_EQ(a[k].transmittance, b[k].transmittance) << "slice " << k;
            EXPECT_EQ(a[k].luminance, b[k].luminance) << "slice " << k;
        } else {
            EXPECT_LT(b[k].transmittance.g, a[k].transmittance.g) << "slice " << k;
        }
    }
}

// The GPU marches two midpoint sub-steps per slice. Against a converged
// integration (64 sub-steps) the error is second order in the step: it falls
// about fourfold when the step halves, and at two sub-steps it stays below
// 2 % of the in-scattering and 0.005 in transmittance for long rays from
// the ground and from 3 km (worst at the near slices, where altitude changes
// fastest relative to the step).
TEST(AtmosphereReference, GpuDiscretisationConvergesToTheReference) {
    for (const float altitude : {2.0F, 3000.0F}) {
        const r::ApFrameGpu f = make_frame(altitude, 20.0F, 0.0005F, 1000.0F);
        const ref::LightField light = ref::analytic_light_field(f.medium);
        for (const float elev : {10.0F, 0.0F, -4.0F}) {
            const glm::vec3 dir = direction(30.0F, elev);
            const auto fine = ref::integrate_column(f, dir, light, 64);
            const auto two = ref::integrate_column(f, dir, light, 2);
            const auto four = ref::integrate_column(f, dir, light, 4);
            double err2 = 0.0;
            double err4 = 0.0;
            for (std::uint32_t k = 0; k < fine.size(); ++k) {
                const float scale = max_component(fine[k].luminance);
                if (scale <= 0.0F) continue;
                const float e2 = max_component(glm::abs(two[k].luminance - fine[k].luminance)) / scale;
                const float e4 = max_component(glm::abs(four[k].luminance - fine[k].luminance)) / scale;
                EXPECT_LT(e2, 0.02F) << "altitude " << altitude << " elev " << elev << " slice " << k;
                EXPECT_LT(max_component(glm::abs(two[k].transmittance - fine[k].transmittance)), 0.005F);
                err2 += e2;
                err4 += e4;
            }
            if (err2 > 1e-4) {
                EXPECT_GT(err2 / std::max(err4, 1e-12), 2.5) << "not second order: " << err2 << " vs " << err4;
            }
        }
    }
}

// The closed-form height-fog optical depth against quadrature, for rays that
// stay in the uniform layer, cross its top going up or down, run level
// above it and stay far above it.
TEST(AtmosphereReference, HeightFogOpticalDepthIsExact) {
    const glm::vec4 fog{0.003F, 0.004F, 250.0F, 0.0F};
    struct Ray {
        float y0, dir_y, t0, t1;
    };
    for (const Ray ray : {Ray{100.0F, 0.0F, 0.0F, 3000.0F}, Ray{100.0F, 0.2F, 0.0F, 5000.0F},
                          Ray{2000.0F, -0.3F, 500.0F, 9000.0F}, Ray{600.0F, 0.0F, 0.0F, 4000.0F},
                          Ray{3000.0F, 0.05F, 100.0F, 20000.0F}, Ray{180.0F, 1e-6F, 0.0F, 800.0F}}) {
        double numeric = 0.0;
        const int n = 200000;
        const double dt = double(ray.t1 - ray.t0) / n;
        for (int i = 0; i < n; ++i) {
            const double y = ray.y0 + ray.dir_y * (ray.t0 + (i + 0.5) * dt);
            numeric += fog.x * std::exp(-fog.y * std::max(y - fog.z, 0.0)) * dt;
        }
        const float exact = ref::height_fog_optical_depth(fog, ray.y0, ray.dir_y, ray.t0, ray.t1);
        EXPECT_NEAR(exact, numeric, 1e-4 * numeric + 1e-6) << "y0 " << ray.y0 << " dir_y " << ray.dir_y;
    }
    EXPECT_EQ(ref::height_fog_optical_depth({0.0F, 0.01F, 0.0F, 0.0F}, 0.0F, 0.1F, 0.0F, 100.0F), 0.0F);
    EXPECT_EQ(ref::height_fog_optical_depth(fog, 0.0F, 0.1F, 50.0F, 50.0F), 0.0F);
}

// Earth by default; the densities scale every coefficient of their
// constituent; out-of-range values are clamped into what the integrators
// take; the camera's radius follows its altitude and stays in the air.
TEST(AtmosphereReference, SettingsMapToTheMedium) {
    const r::AtmosphereMediumGpu earth = r::make_atmosphere_medium({});
    EXPECT_EQ(glm::vec3(earth.rayleigh), r::earth_rayleigh_scatter);
    EXPECT_FLOAT_EQ(earth.rayleigh.w, 8.0F);
    EXPECT_FLOAT_EQ(earth.mie.x, r::earth_mie_scatter);
    EXPECT_FLOAT_EQ(earth.mie.y, r::earth_mie_absorb);
    EXPECT_FLOAT_EQ(earth.mie.z, 1.2F);
    EXPECT_FLOAT_EQ(earth.mie.w, 0.8F);
    EXPECT_EQ(glm::vec3(earth.ozone), r::earth_ozone_absorb);
    EXPECT_EQ(glm::vec3(earth.ground), r::earth_ground_albedo);

    r::AtmosphereSettings hazy;
    hazy.mie_density = 4.0F;
    hazy.rayleigh_density = 2.0F;
    const r::AtmosphereMediumGpu h = r::make_atmosphere_medium(hazy);
    EXPECT_FLOAT_EQ(h.mie.x, 4.0F * r::earth_mie_scatter);
    EXPECT_FLOAT_EQ(h.mie.y, 4.0F * r::earth_mie_absorb);
    EXPECT_FLOAT_EQ(h.rayleigh.b, 2.0F * r::earth_rayleigh_scatter.b);

    r::AtmosphereSettings bad;
    bad.rayleigh_scale_height_km = 0.0F;
    bad.mie_anisotropy = 1.0F;
    bad.mie_density = -3.0F;
    const r::AtmosphereMediumGpu b = r::make_atmosphere_medium(bad);
    EXPECT_GT(b.rayleigh.w, 0.0F);
    EXPECT_LT(b.mie.w, 1.0F);
    EXPECT_EQ(b.mie.x, 0.0F);

    r::AtmosphereSettings s;
    EXPECT_FLOAT_EQ(r::atmosphere_camera_radius_km(s, 0.0F), r::atmosphere_ground_radius_km + 0.2F);
    EXPECT_NEAR(r::atmosphere_camera_radius_km(s, 2800.0F), r::atmosphere_ground_radius_km + 3.0F, 1e-3F);
    EXPECT_GT(r::atmosphere_camera_radius_km(s, -5000.0F), r::atmosphere_ground_radius_km);
    EXPECT_LT(r::atmosphere_camera_radius_km(s, 1.0e9F), r::atmosphere_top_radius_km);
}

// More haze (aerosols) means less transmittance to the same distance and
// whiter, brighter haze; a thinner atmosphere (shorter scale heights) the
// opposite. The settings reach the integration.
TEST(AtmosphereReference, DenserHazeHidesMore) {
    const glm::vec3 dir = direction(0.0F, -2.0F);
    r::ApFrameGpu clear = make_frame(1500.0F, 35.0F);
    r::ApFrameGpu hazy = clear;
    r::AtmosphereSettings s;
    s.mie_density = 5.0F;
    hazy.medium = r::make_atmosphere_medium(s);
    const auto a = ref::integrate_column(clear, dir, ref::analytic_light_field(clear.medium), 2);
    const auto b = ref::integrate_column(hazy, dir, ref::analytic_light_field(hazy.medium), 2);
    const std::uint32_t k = 20; // ~38 km
    EXPECT_LT(b[k].transmittance.g, a[k].transmittance.g);
    EXPECT_GT(b[k].luminance.r, a[k].luminance.r);
    // The clear air's haze is blue; the aerosols' is greyer.
    EXPECT_GT(a[k].luminance.b / a[k].luminance.r, b[k].luminance.b / b[k].luminance.r);
}
