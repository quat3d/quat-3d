// The ambient illuminance table (#211, #225) against the atmosphere it was
// cooked from: the transmittance and sky-irradiance LUTs, sampled as
// lib/atmosphere.slang ground_irradiance_from samples them.
//   - At the table's elevations the cooked values match within 2 %: the
//     LUTs are stored in RGBA16F / RGBA32F and computed by the driver's
//     shader precision, so a re-bake on another device differs by ~0.1 %.
//     Below -8 deg the skylight is ~5x10^-6 of noon's and MoltenVK's
//     fast-math Metal moved it by ~2.5 % (pre-R27.4 LUT, -10 deg: 0.0116 vs
//     0.0113 lux); there 5 %: the dusk curve is 0 below ~0.87 lux and does
//     not read it.
//   - Between them (sun -6..90 deg) the CPU interpolation (linear for the
//     transmittance, geometric for the sky) stays within 6 % of the LUTs:
//     the curves are smooth over the 1-15 deg spacing. Deeper twilight drops
//     ~50x over 2 deg and is only checked at the samples.
// The table is cooked by this file's DISABLED_CookTable (R27.4), which
// prints it in source form from the same LUT samplers:
//   engine_tests --gtest_also_run_disabled_tests \
//                --gtest_filter=GpuAmbientIlluminance.DISABLED_CookTable

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/ambient_illuminance.hpp"
#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/hdri_math.hpp"
#include "engine/renderer/photometry.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace ph = engine::renderer::photometry;

// lib/atmosphere.slang ATMOS_GROUND_RADIUS / ATMOS_TOP_RADIUS (km).
constexpr float k_ground = 6360.0F;
constexpr float k_top = 6460.0F;

[[nodiscard]] glm::vec3 bilinear(const std::vector<glm::vec4>& t, int w, int h, float u, float v) {
    const float x = u * static_cast<float>(w) - 0.5F;
    const float y = v * static_cast<float>(h) - 0.5F;
    const int x0 = std::clamp(static_cast<int>(std::floor(x)), 0, w - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(y)), 0, h - 1);
    const int x1 = std::min(x0 + 1, w - 1);
    const int y1 = std::min(y0 + 1, h - 1);
    const float fx = std::clamp(x - std::floor(x), 0.0F, 1.0F);
    const float fy = std::clamp(y - std::floor(y), 0.0F, 1.0F);
    const auto at = [&](int i, int j) { return glm::vec3(t[static_cast<std::size_t>(j * w + i)]); };
    return glm::mix(glm::mix(at(x0, y0), at(x1, y0), fx), glm::mix(at(x0, y1), at(x1, y1), fx),
                    fy);
}

// sample_transmittance at ground level (transmittance_uv_from).
[[nodiscard]] float lut_transmittance(const std::vector<glm::vec4>& t, float elevation_deg) {
    const float mu = std::sin(glm::radians(elevation_deg));
    if (mu <= 0.0F) return 0.0F;
    const float r = k_ground + 1e-3F;
    const float h = std::sqrt(k_top * k_top - k_ground * k_ground);
    const float rho = std::sqrt(std::max(r * r - k_ground * k_ground, 0.0F));
    const float d = std::max(0.0F, -r * mu + std::sqrt(std::max(r * r * (mu * mu - 1.0F) +
                                                                     k_top * k_top,
                                                                 0.0F)));
    const float d_min = k_top - r;
    const float d_max = rho + h;
    const glm::vec2 uv{(d - d_min) / std::max(d_max - d_min, 1e-6F), rho / h};
    return r::luminance(bilinear(t, static_cast<int>(r::AtmospherePass::transmittance_extent.width),
                              static_cast<int>(r::AtmospherePass::transmittance_extent.height),
                              uv.x, uv.y));
}

// sample_sky_irradiance (geometric between texels), in lux for the
// reference sun.
[[nodiscard]] float lut_sky_lux(const std::vector<glm::vec4>& s, float elevation_deg) {
    const float mu = std::sin(glm::radians(elevation_deg));
    const float n = static_cast<float>(r::AtmospherePass::sky_irradiance_extent.width - 1);
    const float x = std::clamp((mu + 0.5F) / 1.5F, 0.0F, 1.0F) * n;
    const auto i0 = static_cast<std::size_t>(std::min(x, n - 1.0F));
    const float f = x - static_cast<float>(i0);
    const glm::vec3 a = glm::max(glm::vec3(s[i0]), glm::vec3(1e-30F));
    const glm::vec3 b = glm::max(glm::vec3(s[i0 + 1]), glm::vec3(1e-30F));
    const glm::vec3 v = glm::exp2(glm::mix(glm::log2(a), glm::log2(b), f));
    return r::luminance(v) * ph::k_sun_reference_lux;
}

} // namespace

TEST(GpuAmbientIlluminance, TableMatchesTheAtmosphereLuts) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const VkExtent2D te = r::AtmospherePass::transmittance_extent;
    const VkExtent2D se = r::AtmospherePass::sky_irradiance_extent;
    auto trans = quat::test::read_rgba16f(*g, pass->transmittance_image(), 0, 0, te.width,
                                          te.height);
    ASSERT_OK(trans);
    auto sky = quat::test::read_rgba32f(*g, pass->sky_irradiance_image(), se.width, se.height);
    ASSERT_OK(sky);

    const auto expect_close = [](float table, float lut, float tolerance, const char* what,
                                 float elevation) {
        if (lut == 0.0F) {
            EXPECT_EQ(table, 0.0F) << what << " at " << elevation << " deg";
            return;
        }
        EXPECT_NEAR(table / lut, 1.0F, tolerance)
            << what << " at " << elevation << " deg: table " << table << ", LUT " << lut;
    };
    for (const float e : {-10.0F, -8.0F, -6.0F, -4.8F, -2.0F, 0.0F, 1.0F, 2.5F, 4.0F, 5.5F, 8.0F,
                          10.0F, 13.0F, 20.0F, 30.0F, 45.0F, 64.6F, 90.0F}) {
        const bool sample = e == std::round(e) && e != 64.6F && e != 2.5F && e != 5.5F;
        const bool smooth = e >= -6.0F;
        if (!sample && !smooth) continue;
        const float tolerance = !sample ? 0.06F : (e < -8.0F ? 0.05F : 0.02F);
        expect_close(ph::atmosphere_sun_transmittance(e), lut_transmittance(*trans, e),
                     tolerance, "transmittance", e);
        expect_close(ph::atmosphere_sky_illuminance_lux(e), lut_sky_lux(*sky, e), tolerance,
                     "sky", e);
    }
}

namespace {

// A float as a C++ literal at the table's precision ("0.042006F", "0.0F").
[[nodiscard]] std::string literal(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.6g", static_cast<double>(v));
    std::string s(buf);
    if (s.find_first_of(".e") == std::string::npos) s += ".0";
    return s + "F";
}

} // namespace

// Prints k_atmosphere from this device's LUTs through photometry::
// cook_ambient_table (R27.4: cooked on lavapipe). Run it, paste its rows over the
// table and rerun TableMatchesTheAtmosphereLuts.
TEST(GpuAmbientIlluminance, DISABLED_CookTable) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const VkExtent2D te = r::AtmospherePass::transmittance_extent;
    const VkExtent2D se = r::AtmospherePass::sky_irradiance_extent;
    auto trans = quat::test::read_rgba16f(*g, pass->transmittance_image(), 0, 0, te.width,
                                          te.height);
    ASSERT_OK(trans);
    auto sky = quat::test::read_rgba32f(*g, pass->sky_irradiance_image(), se.width, se.height);
    ASSERT_OK(sky);
    // The engine's cook (the one AtmospherePass runs on its live LUTs);
    // LiveTableIsTheLutsCookedOnTheHost checks it against this file's
    // samplers.
    const ph::AmbientTable table = ph::cook_ambient_table(*trans, *sky);
    std::string rows;
    for (std::size_t i = 0; i < table.size(); ++i) {
        const ph::AtmosphereSample& row = table[i];
        rows += (i % 3 == 0) ? "    " : " ";
        rows += "{" + literal(row.elevation_deg) + ", " + literal(row.sun_transmittance) + ", " +
                literal(row.sky_lux) + "},";
        if (i % 3 == 2 || i + 1 == table.size()) rows += "\n";
    }
    std::printf("%s", rows.c_str());
}

// #271: the ambient table follows the atmosphere the frame renders with.
// AtmospherePass reads its transmittance and sky-irradiance LUTs back after
// every bake and cooks the table on the host (photometry::cook_ambient_table);
// these tests read the same LUTs back independently and sample them with this
// file's samplers (the reference), so a broken copy, layout or half-float
// decode in the pass's read-back shows as a mismatch.

namespace {

// This file's samplers over the pass's current LUTs, row by row against
// `table`: transmittance within 1e-5 (absolute; the same floats through two
// implementations of the same arithmetic) and the sky within 1e-5 relative.
void expect_table_is_the_luts(quat::test::GpuContext& g, const r::AtmospherePass& pass,
                              const ph::AmbientTable& table) {
    const VkExtent2D te = r::AtmospherePass::transmittance_extent;
    const VkExtent2D se = r::AtmospherePass::sky_irradiance_extent;
    auto trans = quat::test::read_rgba16f(g, pass.transmittance_image(), 0, 0, te.width,
                                          te.height);
    ASSERT_OK(trans);
    auto sky = quat::test::read_rgba32f(g, pass.sky_irradiance_image(), se.width, se.height);
    ASSERT_OK(sky);
    for (const ph::AtmosphereSample& row : table) {
        const float e = row.elevation_deg;
        EXPECT_NEAR(row.sun_transmittance, lut_transmittance(*trans, e), 1e-5F) << e << " deg";
        const float want = lut_sky_lux(*sky, e);
        EXPECT_NEAR(row.sky_lux / want, 1.0F, 1e-5F) << e << " deg: " << row.sky_lux << " vs "
                                                     << want;
    }
}

// vista_haze's medium: hazier air (2.8 km up; the table is the ground's).
[[nodiscard]] r::AtmosphereView hazy_view() {
    r::AtmosphereSettings s;
    s.mie_density = 1.6F;
    r::AtmosphereView v;
    v.medium = r::make_atmosphere_medium(s);
    return v;
}

const glm::vec3 k_sun{0.6F, 0.3F, -0.74F};

} // namespace

TEST(GpuAmbientIlluminance, LiveTableIsTheLutsCookedOnTheHost) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    // Ready at create (the bake's submit waited for the copy too).
    expect_table_is_the_luts(*g, *pass, pass->ambient_table());
    // The default medium's live table is the cooked default (the bounds of
    // TableMatchesTheAtmosphereLuts).
    const ph::AmbientTable& def = ph::default_ambient_table();
    for (std::size_t i = 0; i < def.size(); ++i) {
        const ph::AtmosphereSample& live = pass->ambient_table()[i];
        EXPECT_NEAR(live.sky_lux / def[i].sky_lux, 1.0F, def[i].elevation_deg < -8.0F ? 0.05F : 0.02F)
            << def[i].elevation_deg << " deg";
        EXPECT_NEAR(live.sun_transmittance, def[i].sun_transmittance, 0.02F)
            << def[i].elevation_deg << " deg";
    }
}

TEST(GpuAmbientIlluminance, LiveTableFollowsTheMedium) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    ASSERT_OK(pass->ensure_skyview(k_sun, {}, hazy_view())); // rebake + read-back
    const ph::AmbientTable& live = pass->ambient_table();
    expect_table_is_the_luts(*g, *pass, live);

    // 1.6x the aerosols under a 3 deg sun: the direct sun dims (more Mie
    // extinction along the long slant path) while the skylight holds (the
    // extra scattering into the sky and the extra extinction of it nearly
    // cancel: 2293 vs 2298 lux on lavapipe), so the open ground is ~1.7 %
    // darker, and the dusk curve reads this medium's light.
    const ph::AmbientTable& def = ph::default_ambient_table();
    EXPECT_LT(ph::atmosphere_sun_transmittance(5.0F, live),
              0.95F * ph::atmosphere_sun_transmittance(5.0F, def))
        << "sun transmittance at 5 deg";
    const ph::SunIllumination low_sun{3.0F, 3.0F, true};
    const float lux_live = ph::estimate_ambient_illuminance_lux(low_sun, live);
    const float lux_def = ph::estimate_ambient_illuminance_lux(low_sun);
    EXPECT_LT(lux_live, 0.995F * lux_def) << "open-ground illuminance under a 3 deg sun";
    EXPECT_NE(ph::dusk_weight(lux_live), ph::dusk_weight(lux_def));
}

TEST(GpuAmbientIlluminance, GraphRebakeLandsWhenItsFrameSlotComesRound) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    pass->set_frames_in_flight(2);
    const ph::AmbientTable before = pass->ambient_table();
    // One frame of the loop: add_skyview_update_to_graph after the slot's
    // fence (here every frame is waited whole), then the graph.
    const auto frame = [&]() {
        engine::rhi::TransientImagePool pool(g->device, g->allocator);
        engine::rhi::RenderGraph graph(pool);
        auto added = pass->add_skyview_update_to_graph(graph, k_sun, {}, hazy_view());
        ASSERT_OK(added);
        ASSERT_OK(graph.compile());
        ASSERT_OK(quat::test::submit_and_wait(g->device,
                                              [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
    };
    const auto same = [](const ph::AmbientTable& a, const ph::AmbientTable& b) {
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i].sun_transmittance != b[i].sun_transmittance || a[i].sky_lux != b[i].sky_lux) {
                return false;
            }
        }
        return true;
    };
    frame(); // frame N: rebake + LUT copy in the rebake pass
    EXPECT_TRUE(same(pass->ambient_table(), before)) << "frame N: the copy is in flight";
    frame(); // N + 1: the other slot; N's fence not yet waited by the loop
    EXPECT_TRUE(same(pass->ambient_table(), before)) << "frame N + 1: still the old table";
    frame(); // N + 2: N's slot comes round (its fence waited): the copy is read
    EXPECT_FALSE(same(pass->ambient_table(), before)) << "frame N + 2: the new medium's table";
    expect_table_is_the_luts(*g, *pass, pass->ambient_table());
}

// #271: the dusk weight is continuous across a re-bake. Over the dusk curve's
// range (sun -8..+6 deg, the world clock's and the reference sun) a small
// medium step (5 % more aerosols) moves the weight by no more than the curve's
// slope allows for the illuminance it moves (|dw| <= |d log2 E| / the knees'
// narrowest log2 span), and re-baking the same medium gives the same table,
// bit for bit, so the weight does not move at all.
TEST(GpuAmbientIlluminance, DuskWeightIsContinuousAcrossARebake) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const r::AtmosphereView base;  // the default medium
    r::AtmosphereSettings stepped_settings;
    stepped_settings.mie_density = 1.05F;
    r::AtmosphereView stepped;
    stepped.medium = r::make_atmosphere_medium(stepped_settings);

    ASSERT_OK(pass->ensure_skyview(k_sun, {}, base));
    const ph::AmbientTable a = pass->ambient_table();
    ASSERT_OK(pass->ensure_skyview(k_sun, {}, stepped)); // rebake
    const ph::AmbientTable b = pass->ambient_table();
    ASSERT_OK(pass->ensure_skyview(k_sun, {}, base)); // rebake back
    const ph::AmbientTable a2 = pass->ambient_table();

    const auto& k = ph::k_dusk_illuminance_lux;
    const float span = std::min(std::log2(k[1] / k[0]), std::log2(k[3] / k[2]));
    float worst = 0.0F;
    for (const float intensity : {3.0F, ph::k_sun_reference_lux / ph::k_nits_per_unit}) {
        for (float e = -8.0F; e <= 6.0F + 1e-3F; e += 0.25F) {
            const ph::SunIllumination sun{e, intensity, true};
            const float la = ph::estimate_ambient_illuminance_lux(sun, a);
            const float lb = ph::estimate_ambient_illuminance_lux(sun, b);
            const float dw = std::abs(ph::dusk_weight(lb) - ph::dusk_weight(la));
            EXPECT_LE(dw, std::abs(std::log2(lb / la)) / span + 1e-6F)
                << "sun " << e << " deg, intensity " << intensity;
            worst = std::max(worst, dw);
            EXPECT_EQ(ph::dusk_weight(ph::estimate_ambient_illuminance_lux(sun, a2)),
                      ph::dusk_weight(la))
                << "same medium re-baked: sun " << e << " deg";
        }
    }
    EXPECT_LT(worst, 0.05F) << "a 5 % aerosol step moves the dusk weight by at most 0.05";
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a2[i].sun_transmittance, a[i].sun_transmittance) << a[i].elevation_deg;
        EXPECT_EQ(a2[i].sky_lux, a[i].sky_lux) << a[i].elevation_deg;
    }
    std::printf("[#271] 5 %% aerosol step: largest dusk-weight change %.4f\n", worst);
}
