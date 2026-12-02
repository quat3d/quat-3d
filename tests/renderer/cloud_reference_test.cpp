// The cloud model's CPU reference (R13.4, cloud_reference.hpp mirrors
// lib/clouds.slang): the step integration is exact for a constant medium
// (Hillaire 2015's energy-conserving form), the phase functions are
// normalised, Wrenninge's octaves never add energy beyond their weights, a
// lit slab matches its closed form, and the layer the frame builds follows
// the weather (anchoring, downwind drift, type, lights).

#include <cmath>
#include <numbers>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/cloud_reference.hpp"

namespace {

namespace r = engine::renderer;
namespace cr = engine::renderer::cloud_reference;

[[nodiscard]] r::CloudLayerGpu default_layer() {
    return r::make_cloud_layer(r::CloudSettings{}, false, glm::vec3(0.0F), r::CloudLights{});
}

TEST(CloudReference, StepIntegrationIsExactForAConstantMedium) {
    const glm::vec3 s(0.3F, 0.5F, 0.7F);
    for (const float sigma : {0.01F, 1.0F, 25.0F}) {
        const float length = 2.0F;
        const glm::vec3 exact = s * (1.0F - std::exp(-sigma * length)) / sigma;
        for (const int steps : {1, 7, 64}) {
            float trans = 1.0F;
            glm::vec3 sum(0.0F);
            const float dt = length / static_cast<float>(steps);
            for (int i = 0; i < steps; ++i) sum += cr::integrate_step(s, sigma, dt, trans);
            // Float rounding only: 1 - exp(-x) cancels for small x (~1e-4
            // relative at sigma dt = 3e-4), identically on the GPU.
            for (int k = 0; k < 3; ++k) EXPECT_NEAR(sum[k], exact[k], 3e-4F * exact[k]);
            EXPECT_NEAR(trans, std::exp(-sigma * length), 1e-6F);
        }
    }
    // A naive Riemann sum (S dt per step) overshoots in dense media: the
    // reason for the closed form (Hillaire 2015, fig. 13).
    float trans = 1.0F;
    const glm::vec3 one(1.0F);
    const glm::vec3 exact = cr::integrate_step(one, 25.0F, 0.5F, trans);
    EXPECT_LT(exact.x, 0.5F);
}

TEST(CloudReference, PhaseFunctionsAreNormalised) {
    const r::CloudLayerGpu l = default_layer();
    for (const float g : {-0.5F, 0.0F, 0.3F, 0.8F}) {
        double hg = 0.0;
        double dual = 0.0;
        constexpr int n = 20000;
        for (int i = 0; i < n; ++i) {
            const double mu = -1.0 + (static_cast<double>(i) + 0.5) * 2.0 / n;
            hg += cr::hg_phase(static_cast<float>(mu), g) * (2.0 / n);
            dual += cr::cloud_phase(l, static_cast<float>(mu), std::max(g, 0.0F) + 0.1F) *
                    (2.0 / n);
        }
        // Integral over the sphere = 2 pi * integral over mu.
        EXPECT_NEAR(hg * 2.0 * std::numbers::pi, 1.0, 2e-3) << "g " << g;
        EXPECT_NEAR(dual * 2.0 * std::numbers::pi, 1.0, 2e-3) << "g " << g;
    }
}

TEST(CloudReference, MultipleScatteringConservesEnergy) {
    // Over the sphere of view directions the phase integrates to 1, and the
    // diffuse term (each stream's radiance F / pi over the hemisphere it
    // travels in) to 2 (F-diffuse + F+). The streams are written here from
    // Stephens' Example 15.3 directly (slab depth tau + away; gamma the
    // Eddington closure's gamma1 at w = 1, Toon et al. 1989 Table 1):
    // F- = T (1 + gamma away), F+ = T gamma away,
    // T = 1 / (1 + gamma (tau + away)).
    const r::CloudLayerGpu l = default_layer();
    const glm::vec3 e(1.0F);
    const float sigma_s = 2.0F;
    const double g = static_cast<double>(r::k_cloud_asymmetry);
    const double gamma = (7.0 - (4.0 + 3.0 * g)) / 4.0;
    for (const float tau : {0.0F, 0.5F, 2.0F, 8.0F, 30.0F, 200.0F}) {
        for (const float away : {0.0F, 1.0F, 20.0F, 300.0F}) {
            double total = 0.0;
            constexpr int n = 8000;
            for (int i = 0; i < n; ++i) {
                const double mu = -1.0 + (static_cast<double>(i) + 0.5) * 2.0 / n;
                total += cr::light_scattering(l, e, sigma_s, tau, away, static_cast<float>(mu)).x *
                         (2.0 / n) * 2.0 * std::numbers::pi;
            }
            const double t = 1.0 / (1.0 + gamma * (tau + away));
            const double direct = std::exp(-static_cast<double>(tau));
            const double down = std::max(t * (1.0 + gamma * away) - direct, 0.0);
            const double up = t * gamma * away;
            EXPECT_NEAR(total, sigma_s * (direct + 2.0 * (down + up)), 3e-3 * sigma_s)
                << tau << " " << away;
            // The streams never carry more than the light entering the lit
            // face and its reflection (F- + F+ <= 2 E), so the scalar flux
            // 2 (F- + F+) stays under 4 E.
            EXPECT_LE(t * (1.0 + 2.0 * gamma * away), 2.0 + 1e-9) << tau << " " << away;
            EXPECT_LE(total, sigma_s * 4.0 * 1.002) << tau << " " << away;
            EXPECT_GE(total, sigma_s * direct * 0.998) << tau << " " << away;
        }
    }
}

// A homogeneous non-absorbing slab of optical depth tau* under an overhead
// light, marched with light_scattering and integrate_step: the radiance
// leaving its lit face (seen from above) and its shaded face (from below)
// against the two-stream solution's reflectance and transmittance, R / pi
// and T / pi (Stephens eq. 15.20; R / T = gamma tau*). Checked independently
// of the implementation's formula: it failed with one stream scattered
// isotropically (lit face ~2.5x too dim, #316's review).
TEST(CloudReference, SlabFacesMatchTheTwoStreamSolution) {
    r::CloudLayerGpu l = default_layer();
    l.medium.y = 1.0F; // conservative scattering, as the two-stream solution
    // Eddington closure (Toon et al. 1989, Table 1), w = 1.
    const float gamma = (7.0F - (4.0F + 3.0F * r::k_cloud_asymmetry)) / 4.0F;
    const glm::vec3 e(1.0F);
    for (const float tau_star : {15.0F, 30.0F, 60.0F}) {
        constexpr int steps = 4000;
        const float dtau = tau_star / steps;
        // Seen from above: the view ray travels down, against the light
        // (cos theta = -1); depth from the lit face is the march's depth.
        float trans = 1.0F;
        glm::vec3 top(0.0F);
        for (int i = 0; i < steps; ++i) {
            const float depth = (static_cast<float>(i) + 0.5F) * dtau;
            const glm::vec3 s =
                cr::light_scattering(l, e, 1.0F, depth, tau_star - depth, -1.0F, 1.0F);
            top += cr::integrate_step(s, 1.0F, dtau, trans);
        }
        // Seen from below: the view ray travels up, toward the light.
        trans = 1.0F;
        glm::vec3 bottom(0.0F);
        for (int i = 0; i < steps; ++i) {
            const float depth = tau_star - (static_cast<float>(i) + 0.5F) * dtau;
            const glm::vec3 s =
                cr::light_scattering(l, e, 1.0F, depth, tau_star - depth, 1.0F, 1.0F);
            bottom += cr::integrate_step(s, 1.0F, dtau, trans);
        }
        const float t = 1.0F / (1.0F + gamma * tau_star);
        const float r_slab = 1.0F - t;
        const float pi = std::numbers::pi_v<float>;
        EXPECT_NEAR(top.x, r_slab / pi, 0.25F * r_slab / pi) << "tau* " << tau_star;
        EXPECT_NEAR(bottom.x, t / pi, 0.25F * t / pi) << "tau* " << tau_star;
        EXPECT_NEAR(top.x / bottom.x, gamma * tau_star, 0.25F * gamma * tau_star)
            << "tau* " << tau_star;
    }
}

TEST(CloudReference, TwoStreamFluxesFollowStephens) {
    // Example 15.3: inside a non-absorbing slab of depth tau* lit from above,
    // F- = (1 + gamma (tau* - tau)) / (1 + gamma tau*) and
    // F+ = gamma (tau* - tau) / (1 + gamma tau*), with the Eddington
    // closure's gamma1 = gamma2 at w = 1 (Meador & Weaver 1980; Toon et al.
    // 1989, Table 1: (7 - w (4 + 3g)) / 4). At the far face F- is the
    // transmittance (eq. 15.20b's form), at the lit face F+ the reflectance
    // (15.20a), and R + T = 1.
    const float gamma = (7.0F - (4.0F + 3.0F * r::k_cloud_asymmetry)) / 4.0F;
    for (const float total : {1.0F, 20.0F, 200.0F}) {
        const float t = cr::two_stream_transmittance(total);
        EXPECT_FLOAT_EQ(cr::two_stream_streams(total, 0.0F), t);
        const float reflect = gamma * total / (1.0F + gamma * total);
        EXPECT_NEAR(cr::two_stream_streams(0.0F, total), 1.0F + reflect, 1e-6F);
        EXPECT_NEAR(reflect + t, 1.0F, 1e-6F);
        // The lit side of a cloud is brighter than its shaded side.
        EXPECT_GT(cr::two_stream_streams(0.1F * total, 0.9F * total),
                  cr::two_stream_streams(0.9F * total, 0.1F * total));
    }
    // A thin cloud's streams are the light entering it.
    EXPECT_NEAR(cr::two_stream_streams(0.0F, 0.0F), 1.0F, 1e-6F);
}

TEST(CloudReference, TwoStreamTransmittanceFollowsStephens) {
    // The form of Stephens' eq. 15.20b (AT622 notes sec. 15): T = 1 / (1 + gamma tau)
    // for a non-absorbing slab, R = 1 - T, here with the Eddington closure's
    // gamma = 3 (1 - g) / 4 (Toon et al. 1989, Table 1, w = 1): the
    // diffusion limit of thick slabs. Deep decks still pass light, falling
    // as 1 / tau, not exponentially.
    const float g = r::k_cloud_asymmetry;
    EXPECT_FLOAT_EQ(cr::two_stream_transmittance(0.0F), 1.0F);
    for (const float tau : {1.0F, 10.0F, 60.0F, 200.0F}) {
        EXPECT_FLOAT_EQ(cr::two_stream_transmittance(tau),
                        1.0F / (1.0F + 0.75F * (1.0F - g) * tau));
    }
    // A raining nimbostratus (tau ~ 200) still lets ~4 % through.
    EXPECT_NEAR(cr::two_stream_transmittance(200.0F), 1.0F / 23.5F, 1e-6F);
    EXPECT_FLOAT_EQ(cr::two_stream_transmittance(-1.0F), 1.0F);
}

// A homogeneous slab under an overhead light, seen from straight above:
// single scattering reflected toward the light's direction has the closed
// form E sigma_s p (1 - exp(-2 sigma H)) / (2 sigma).
TEST(CloudReference, LitSlabMatchesItsClosedForm) {
    const r::CloudLayerGpu l = default_layer();
    const float sigma = 3.0F;
    const float sigma_s = sigma * l.medium.y;
    const float height = 1.2F;
    const glm::vec3 e(1.0F);
    const float cos_theta = -1.0F; // light from above, viewer above: backscatter
    constexpr int steps = 512;
    const float dt = height / steps;
    float trans = 1.0F;
    glm::vec3 lum(0.0F);
    for (int i = 0; i < steps; ++i) {
        const float depth = (static_cast<float>(i) + 0.5F) * dt; // below the top
        // In-scatter probability 0: single scattering only.
        const glm::vec3 s =
            cr::light_scattering(l, e, sigma_s, sigma * depth, 0.0F, cos_theta, 0.0F);
        lum += cr::integrate_step(s, sigma, dt, trans);
    }
    const float p = cr::cloud_phase(l, cos_theta, 1.0F);
    const float exact = sigma_s * p * (1.0F - std::exp(-2.0F * sigma * height)) / (2.0F * sigma);
    EXPECT_NEAR(lum.x, exact, 0.005F * exact);
}

// The cirrus is lit from above and seen from below: single scattering
// transmitted through the slab. Integrate it directly (light attenuated
// down to optical depth x, scattered, then attenuated from x to the bottom
// along the view) and compare with the closed form, including equal cosines
// (its limit) and the thick, low-sun case the reflection form overstated.
TEST(CloudReference, CirrusTransmissionMatchesTheSlabIntegral) {
    struct Case {
        float tau, mu_s, mu_v;
    };
    for (const Case c : {Case{0.05F, 0.8F, 0.6F}, Case{0.5F, 0.5F, 0.5F}, Case{3.0F, 0.1F, 0.7F},
                         Case{1.0F, 0.9F, 0.3F}, Case{2.0F, 0.6F, 0.6006F}}) {
        constexpr int steps = 20000;
        double sum = 0.0;
        const double dx = static_cast<double>(c.tau) / steps;
        for (int i = 0; i < steps; ++i) {
            const double x = (i + 0.5) * dx;
            sum += std::exp(-x / c.mu_s) * std::exp(-(c.tau - x) / c.mu_v) * dx / c.mu_v;
        }
        EXPECT_NEAR(cr::cirrus_transmitted(c.tau, c.mu_s, c.mu_v), sum, 1e-4 + 1e-3 * sum)
            << "tau " << c.tau << " mu_s " << c.mu_s << " mu_v " << c.mu_v;
    }
    // Thin: the slant optical depth along the view.
    EXPECT_NEAR(cr::cirrus_transmitted(1e-3F, 0.7F, 0.4F), 1e-3F / 0.4F, 1e-5F);
}

TEST(CloudLayer, FollowsSettingsWeatherAndLights) {
    r::CloudSettings c;
    c.coverage = 0.5F;
    c.wind_speed = 10.0F;
    c.wind_dir_deg = 0.0F; // toward +X
    c.time_s = 100.0F;
    const glm::vec3 camera(2000.0F, 50.0F, -1000.0F);
    const r::CloudLayerGpu l = r::make_cloud_layer(c, false, camera, r::CloudLights{});
    // Field coordinate = world - drift: anchor = camera km - drift (1 km).
    EXPECT_NEAR(l.offset.x, 2.0F - 1.0F, 1e-5F);
    EXPECT_NEAR(l.offset.y, -1.0F, 1e-5F);
    // The detail field drifts further downwind than the base.
    EXPECT_LT(l.offset.z, 0.0F);

    // With weather the frame's offset is used as is.
    r::CloudSettings w = c;
    w.offset_km = {7.0F, -3.0F};
    const r::CloudLayerGpu lw = r::make_cloud_layer(w, true, camera, r::CloudLights{});
    EXPECT_EQ(lw.offset.x, 7.0F);
    EXPECT_EQ(lw.offset.y, -3.0F);

    // Disabled: no coverage, no cirrus.
    r::CloudSettings off = c;
    off.enabled = false;
    const r::CloudLayerGpu lo = r::make_cloud_layer(off, false, camera, r::CloudLights{});
    EXPECT_EQ(lo.shell.z, 0.0F);
    EXPECT_EQ(lo.cirrus.x, 0.0F);

    // A closing sky turns toward layered cloud.
    r::CloudSettings closed = c;
    closed.coverage = 1.0F;
    closed.type = 1.0F;
    EXPECT_LT(r::make_cloud_layer(closed, false, camera, r::CloudLights{}).shell.w, 0.5F);

    // The moon's light comes through unchanged (relative irradiance).
    r::CloudLights lights;
    lights.moon_to = glm::normalize(glm::vec3(0.0F, 1.0F, 1.0F));
    lights.moon_irradiance = 2.0e-6F;
    const r::CloudLayerGpu lm = r::make_cloud_layer(c, false, camera, lights);
    EXPECT_NEAR(lm.moon.w, 2.0e-6F, 1e-12F);
    EXPECT_NEAR(glm::length(glm::vec3(lm.moon)), 1.0F, 1e-5F);
}

TEST(CloudLayer, HeightProfilesFollowTheType) {
    // GPU Pro 7's per-type gradients: stratus hug the base, stratocumulus
    // reach about half the shell, cumulus nearly all of it. Every type has a
    // flat base (fully covered within its base ramp) and a top that only
    // fades with height, so only the strongest cores tower (#157: a profile
    // widest at the base carved flat lenses).
    EXPECT_GT(cr::height_profile(0.07F, 0.0F), 0.9F);
    EXPECT_EQ(cr::height_profile(0.3F, 0.0F), 0.0F);
    EXPECT_GT(cr::height_profile(0.3F, 0.5F), 0.8F);
    EXPECT_EQ(cr::height_profile(0.6F, 0.5F), 0.0F);
    EXPECT_FLOAT_EQ(cr::height_profile(0.4F, 1.0F), 1.0F);
    EXPECT_GT(cr::height_profile(0.8F, 1.0F), 0.2F);
    EXPECT_EQ(cr::height_profile(0.0F, 1.0F), 0.0F);
    EXPECT_EQ(cr::height_profile(1.0F, 1.0F), 0.0F);
    for (const float type : {0.0F, 0.25F, 0.5F, 0.75F, 1.0F}) {
        const glm::vec3 g = cr::type_gradient(type);
        EXPECT_FLOAT_EQ(cr::height_profile(g.x, type), 1.0F) << "flat base, type " << type;
        // Rising over the base ramp, then never rising again.
        float prev = -1.0F;
        for (float h = 0.0F; h <= g.x; h += 0.01F) {
            const float p = cr::height_profile(h, type);
            EXPECT_GE(p, prev - 1e-6F) << "h " << h << " type " << type;
            prev = p;
        }
        prev = 2.0F;
        for (float h = g.x; h < 1.0F; h += 0.02F) {
            const float p = cr::height_profile(h, type);
            EXPECT_LE(p, prev + 1e-6F) << "h " << h << " type " << type;
            prev = p;
        }
    }
}

TEST(CloudLayer, PrecipitationDeepensEveryType) {
    // Heavy rain falls from nimbostratus (type ~0) and cumulonimbus (type ~1),
    // which fill the shell; without rain the profiles are unchanged, and rain
    // never thins a cloud.
    for (const float type : {0.0F, 0.3F, 0.5F, 1.0F}) {
        for (float h = 0.0F; h < 1.0F; h += 0.05F) {
            EXPECT_EQ(cr::height_profile(h, type, 0.0F), cr::height_profile(h, type));
            EXPECT_GE(cr::height_profile(h, type, 0.7F), cr::height_profile(h, type) - 1e-6F)
                << "h " << h << " type " << type;
        }
        EXPECT_GT(cr::height_profile(0.8F, type, 1.0F), 0.9F) << "type " << type;
    }
}

TEST(CloudReference, InScatterProbabilityWeightsOnlyTheMultipleScattering) {
    // Nubis 2017's depth term: low at thin edges (low-frequency density -> 0),
    // ~1 deep inside the cloud at any height (the base's darkening is the
    // ambient column's, not a second height curve).
    EXPECT_LT(cr::in_scatter_probability(0.5F, 0.0F), 0.06F);
    EXPECT_GT(cr::in_scatter_probability(0.5F, 1.0F), 0.99F);
    EXPECT_GT(cr::in_scatter_probability(0.02F, 1.0F), 0.99F);
    EXPECT_LT(cr::in_scatter_probability(0.6F, 0.3F), cr::in_scatter_probability(0.6F, 0.6F));
    // Higher up the same thin density scatters less (sharper, darker crevices).
    EXPECT_LT(cr::in_scatter_probability(0.9F, 0.4F), cr::in_scatter_probability(0.3F, 0.4F));
    for (float h = 0.0F; h <= 1.0F; h += 0.05F) {
        for (float d = 0.0F; d <= 1.0F; d += 0.1F) {
            const float p = cr::in_scatter_probability(h, d);
            EXPECT_TRUE(std::isfinite(p) && p >= 0.0F && p <= 1.0F) << h << " " << d;
        }
    }
    // Single scattering is untouched; with probability 0 the light is single
    // scattering alone, with 1 the full two-stream diffuse term joins it.
    const r::CloudLayerGpu l = r::make_cloud_layer(r::CloudSettings{}, false, glm::vec3(0.0F),
                                                   r::CloudLights{});
    const glm::vec3 e(1.0F);
    const float tau = 2.0F;
    const float single = l.medium.y * cr::cloud_phase(l, 0.3F, 1.0F) * std::exp(-tau);
    EXPECT_NEAR(cr::light_scattering(l, e, l.medium.y, tau, 4.0F, 0.3F, 0.0F).x, single, 1e-6F);
    EXPECT_EQ(cr::light_scattering(l, e, l.medium.y, tau, 4.0F, 0.3F, 1.0F).x,
              cr::light_scattering(l, e, l.medium.y, tau, 4.0F, 0.3F).x);
    EXPECT_GT(cr::light_scattering(l, e, l.medium.y, tau, 4.0F, 0.3F, 0.5F).x, single);
}

} // namespace
