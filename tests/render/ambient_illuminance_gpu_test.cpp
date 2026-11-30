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
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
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

// The table's elevations (src/renderer/ambient_illuminance.cpp k_atmosphere):
// 1 deg through twilight and the low sun, coarser toward the zenith.
constexpr std::array<float, 26> k_table_elevations = {
    -10.0F, -9.0F, -8.0F, -7.0F, -6.0F, -5.0F, -4.0F, -3.0F, -2.0F, -1.0F, 0.0F, 1.0F, 2.0F,
    3.0F,   4.0F,  5.0F,  6.0F,  8.0F,  10.0F, 13.0F, 16.0F, 20.0F, 30.0F, 45.0F, 60.0F, 90.0F};

// A float as a C++ literal at the table's precision ("0.042006F", "0.0F").
[[nodiscard]] std::string literal(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.6g", static_cast<double>(v));
    std::string s(buf);
    if (s.find_first_of(".e") == std::string::npos) s += ".0";
    return s + "F";
}

} // namespace

// Prints k_atmosphere from this device's LUTs, sampled as the test above
// samples them (R27.4: cooked on lavapipe). Run it, paste its rows over the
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
    std::string rows;
    for (std::size_t i = 0; i < k_table_elevations.size(); ++i) {
        const float e = k_table_elevations[i];
        rows += (i % 3 == 0) ? "    " : " ";
        rows += "{" + literal(e) + ", " + literal(lut_transmittance(*trans, e)) + ", " +
                literal(lut_sky_lux(*sky, e)) + "},";
        if (i % 3 == 2 || i + 1 == k_table_elevations.size()) rows += "\n";
    }
    std::printf("%s", rows.c_str());
}
