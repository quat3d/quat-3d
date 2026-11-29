// Froxel volumetric fog (R13.3) on the GPU against closed forms: a uniform
// medium's transmittance and in-scattering at an opaque surface match
// L = B e^{-sigma d} + albedo A (1 - e^{-sigma d}) (the energy-conserving
// integration is exact for a constant medium, whatever the slicing), the
// analytic height fog continues the froxel grid without a seam, a local fog
// volume only affects the rays that cross it, and the result is stable and
// deterministic frame to frame.

#include <cmath>
#include <cstdint>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/fog_pass.hpp"
#include "support/expect_ok.hpp"
#include "support/fog_scene.hpp"
#include "support/gpu_context.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

namespace r = engine::renderer;
using quat::test::HostImage;
using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;
using quat::test::centre;
using quat::test::depth_at;
using quat::test::fog_scene;
using quat::test::wall_distance;
constexpr glm::vec3 k_background = quat::test::k_fog_background;
constexpr glm::vec3 k_ambient = quat::test::k_fog_ambient;

[[nodiscard]] glm::vec3 expected(float sigma, float d, float albedo) {
    const float t = std::exp(-sigma * d);
    return k_background * t + albedo * k_ambient * (1.0F - t);
}

TEST(FogSlices, DepthMappingRoundTrips) {
    for (const float far_m : {100.0F, 1000.0F, 8000.0F}) {
        EXPECT_NEAR(r::fog_slice_depth(0.0F, far_m), 0.0F, 1e-6F);
        EXPECT_NEAR(r::fog_slice_depth(1.0F, far_m), far_m, far_m * 1e-5F);
        for (const float d : {0.5F, 7.0F, 60.0F, far_m * 0.9F}) {
            EXPECT_NEAR(r::fog_slice_depth(r::fog_slice_w(d, far_m), far_m), d, d * 1e-4F);
        }
    }
}

TEST(FogVolumes, UnitVolumeTransform) {
    const glm::mat4 world = glm::translate(glm::mat4(1.0F), glm::vec3(10.0F, 0.0F, -5.0F)) *
                            glm::scale(glm::mat4(1.0F), glm::vec3(4.0F, 2.0F, 8.0F));
    const r::FogVolumeGpu v = r::make_fog_volume(world, false, 0.05F, glm::vec3(0.8F), 0.2F, 0.0F);
    // The world corner (14, 2, 3) maps to the unit corner (1, 1, 1).
    const glm::vec4 p(14.0F, 2.0F, 3.0F, 1.0F);
    EXPECT_NEAR(glm::dot(v.row0, p), 1.0F, 1e-5F);
    EXPECT_NEAR(glm::dot(v.row1, p), 1.0F, 1e-5F);
    EXPECT_NEAR(glm::dot(v.row2, p), 1.0F, 1e-5F);
    EXPECT_EQ(v.albedo_density.w, 0.05F);
}

TEST(GpuVolumetricFog, UniformMediumMatchesClosedForm) {
    QUAT_REQUIRE_GPU(g);
    for (const float sigma : {0.002F, 0.01F, 0.05F}) {
        for (const float d : {40.0F, 150.0F, 350.0F}) {
            auto h = VolumetricsHarness::create(*g);
            ASSERT_OK(h);
            const float z = depth_at(d);
            ASSERT_NEAR(wall_distance(z), d, d * 1e-3F);
            auto out = (*h)->render(fog_scene(sigma, z), 0, 0.0F);
            ASSERT_OK(out);
            const glm::vec3 got = centre(out->composite);
            const glm::vec3 want = expected(sigma, d, 0.9F);
            for (int k = 0; k < 3; ++k) {
                EXPECT_NEAR(got[k], want[k], 0.02F * want[k] + 2e-3F)
                    << "sigma " << sigma << " d " << d << " channel " << k;
            }
        }
    }
}

TEST(GpuVolumetricFog, AnalyticFogContinuesTheGrid) {
    QUAT_REQUIRE_GPU(g);
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    // Just inside and just beyond the grid's 400 m range: no seam, and the
    // far wall matches the closed form over its whole distance.
    auto inside = (*h)->render(fog_scene(0.004F, depth_at(390.0F)), 0, 0.0F);
    ASSERT_OK(inside);
    (*h)->reset_history();
    auto beyond = (*h)->render(fog_scene(0.004F, depth_at(410.0F)), 0, 0.0F);
    ASSERT_OK(beyond);
    (*h)->reset_history();
    auto far_wall = (*h)->render(fog_scene(0.004F, depth_at(900.0F)), 0, 0.0F);
    ASSERT_OK(far_wall);
    const glm::vec3 a = centre(inside->composite);
    const glm::vec3 b = centre(beyond->composite);
    EXPECT_LT(glm::length(a - b), 0.03F * glm::length(a)) << "no seam at the grid's range";
    const glm::vec3 want = expected(0.004F, 900.0F, 0.9F);
    const glm::vec3 got = centre(far_wall->composite);
    for (int k = 0; k < 3; ++k) EXPECT_NEAR(got[k], want[k], 0.03F * want[k] + 2e-3F);
}

// R27.4: with the fog past the grid integrated in the aerial perspective
// volume, a camera 2.5 km up and a low sun (where the sun's transmittance
// at 200 m and at 2.5 km differ most), the froxel fog and the AP fog meet
// without a seam: both take the sun's transmittance at the fog's altitude.
TEST(GpuVolumetricFog, ApFogContinuesTheGridAtAltitude) {
    QUAT_REQUIRE_GPU(g);
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    const auto scene = [](float depth) {
        VolumetricsScene s = fog_scene(0.004F, depth);
        s.camera = {0.0F, 2500.0F, 0.0F};
        s.target = {0.0F, 2500.0F, -10.0F};
        s.media.base_height_m = 10000.0F; // uniform around the camera
        s.atmosphere = true;
        s.fog_in_ap = true;
        s.atmosphere_settings.world_origin_altitude_m = 0.0F;
        s.clouds.enabled = false;
        s.clouds.coverage = 0.0F;
        s.clouds.cirrus_coverage = 0.0F;
        const float e = glm::radians(4.0F);
        s.sun_to = glm::normalize(glm::vec3(0.6F * std::cos(e), std::sin(e), -0.8F * std::cos(e)));
        s.media.sun_to = s.sun_to;
        s.media.sun_radiance = glm::vec3(3.0F);
        return s;
    };
    auto inside = (*h)->render(scene(depth_at(390.0F)), 0, 0.0F);
    ASSERT_OK(inside);
    (*h)->reset_history();
    auto beyond = (*h)->render(scene(depth_at(410.0F)), 0, 0.0F);
    ASSERT_OK(beyond);
    const glm::vec3 a = centre(inside->composite);
    const glm::vec3 b = centre(beyond->composite);
    // Over 20 m of fog the image changes by ~8 % of the in-scattering step
    // (e^{-0.004 x 20}); a lighting mismatch between the two fogs (the 200 m
    // tint: ~2x redder at 4 deg) moves it by tens of percent.
    EXPECT_LT(glm::length(a - b), 0.04F * glm::length(a))
        << "seam at the grid's range: " << a.r << "," << a.g << "," << a.b << " vs " << b.r
        << "," << b.g << "," << b.b;
}

// R27.4: sky pixels take the analytic fog at its depth, behind the air in
// front of it (lib/media.slang media_fog_over_sky). With the camera inside
// the fog the air in front is negligible and the result is the familiar
// sky T + S; from 2.5 km above a fog layer that lies tens of kilometres
// away below the horizon, the air in front hazes the fog: the pixel stays
// bluer than fog composited in front of everything (the same scene without
// the aerial perspective, where nothing stands in front of the fog).
TEST(GpuVolumetricFog, SkyFogSitsBehindTheAirInFrontOfIt) {
    QUAT_REQUIRE_GPU(g);
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    const auto scene = [](glm::vec3 camera, glm::vec3 target, float base, bool air) {
        VolumetricsScene s = fog_scene(0.0F, 1.0F); // sky everywhere
        s.camera = camera;
        s.target = target;
        s.media.extinction = 0.0004F;
        s.media.height_falloff = 0.003F;
        s.media.base_height_m = base;
        s.media.max_distance_m = 400.0F;
        s.media.sun_to = glm::normalize(glm::vec3(0.3F, 0.6F, -0.7F));
        s.media.sun_radiance = glm::vec3(2.0F);
        s.sun_to = s.media.sun_to;
        s.atmosphere = air;
        s.fog_in_ap = true;
        s.atmosphere_settings.world_origin_altitude_m = 0.0F;
        s.clouds.enabled = false;
        s.clouds.coverage = 0.0F;
        s.clouds.cirrus_coverage = 0.0F;
        return s;
    };
    const auto render = [&](const VolumetricsScene& s) {
        (*h)->reset_history();
        auto out = (*h)->render(s, 0, 0.0F);
        EXPECT_TRUE(out.has_value());
        return out ? centre(out->composite) : glm::vec3(0.0F);
    };
    // Inside the fog, looking 2 deg up: the same as fog in front. (Not
    // level: 2 m up the true horizon is 0.05 deg below level, where rays
    // switch from 250 km of fog to the ground ~5 km away — a real step that
    // the sky fog's quarter-resolution image softens over a few pixels.)
    const glm::vec3 eye_low(0.0F, 2.0F, 0.0F);
    const glm::vec3 up2 = eye_low + glm::vec3(0.0F, std::tan(glm::radians(2.0F)), -1.0F) * 10.0F;
    const glm::vec3 in_front = render(scene(eye_low, up2, 1000.0F, false));
    const glm::vec3 at_depth = render(scene(eye_low, up2, 1000.0F, true));
    EXPECT_LT(glm::length(at_depth - in_front), 0.02F * glm::length(in_front))
        << at_depth.r << "," << at_depth.g << "," << at_depth.b << " vs " << in_front.r << ","
        << in_front.g << "," << in_front.b;
    // 2.5 km up, 3 deg down, over a layer below 450 m (tens of km away).
    const glm::vec3 eye(0.0F, 2500.0F, 0.0F);
    const glm::vec3 down = eye + glm::vec3(0.0F, -std::tan(glm::radians(3.0F)), -1.0F) * 100.0F;
    const glm::vec3 far_front = render(scene(eye, down, 450.0F, false));
    const glm::vec3 far_depth = render(scene(eye, down, 450.0F, true));
    EXPECT_GT(far_depth.b / far_depth.r, far_front.b / far_front.r + 0.03F)
        << "at depth " << far_depth.r << "," << far_depth.g << "," << far_depth.b
        << " in front " << far_front.r << "," << far_front.g << "," << far_front.b;
}

// #222: the analytic fog on sky pixels follows the planet's curvature. From
// 2.8 km over a layer below 450 m, a ray 0.5 deg below level is still
// 1.2 deg above the true horizon (dip 1.70 deg): it bottoms out ~2.5 km up
// and climbs again, so it sees little fog — on a flat world it ran ever
// deeper into the layer, an opaque band between level and the horizon
// (vista-haze-sunset at f30f580c). Toward the horizon the fog thickens
// smoothly, and the rays just above it (tangent ~190 km out) and just below
// it (ending on the ground there) meet without a step. Over a black
// background the pixel is the fog's in-scattering and the air in front.
TEST(GpuVolumetricFog, SkyFogFollowsThePlanetsCurvature) {
    QUAT_REQUIRE_GPU(g);
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    const glm::vec3 eye(0.0F, 2800.0F, 0.0F);
    const auto at = [&](float elevation_deg) {
        VolumetricsScene s = fog_scene(0.0F, 1.0F); // sky everywhere
        s.camera = eye;
        s.target = eye + glm::vec3(0.0F, std::tan(glm::radians(elevation_deg)), -1.0F) * 100.0F;
        s.media.extinction = 0.00012F;
        s.media.height_falloff = 0.0025F;
        s.media.base_height_m = 450.0F;
        s.media.max_distance_m = 400.0F;
        s.media.anisotropy = 0.6F;
        s.media.sun_to = glm::normalize(glm::vec3(0.6F, 0.1F, -0.8F));
        s.media.sun_radiance = glm::vec3(2.0F);
        s.sun_to = s.media.sun_to;
        s.background = glm::vec4(0.0F, 0.0F, 0.0F, 1.0F); // the pixel is the media alone
        s.atmosphere = true;
        s.fog_in_ap = true;
        s.atmosphere_settings.world_origin_altitude_m = 0.0F;
        s.clouds.enabled = false;
        s.clouds.coverage = 0.0F;
        s.clouds.cirrus_coverage = 0.0F;
        (*h)->reset_history();
        auto out = (*h)->render(s, 0, 0.0F);
        EXPECT_TRUE(out.has_value());
        return out ? centre(out->composite) : glm::vec3(0.0F);
    };
    const auto luma = [](glm::vec3 c) { return 0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b; };
    const float dip = glm::degrees(std::acos(6360.0F / (6360.0F + 2.8F)));
    ASSERT_NEAR(dip, 1.70F, 0.01F);
    const float level_below = luma(at(-0.5F));
    const float above = luma(at(-dip + 0.1F));
    const float below = luma(at(-dip - 0.1F));
    ASSERT_GT(above, 0.0F);
    EXPECT_LT(level_below, 0.5F * above)
        << "0.5 deg below level " << level_below << " vs just above the horizon " << above;
    EXPECT_LT(std::abs(above - below), 0.1F * above)
        << "across the horizon: " << above << " above, " << below << " below";
}

TEST(GpuVolumetricFog, LocalVolumeOnlyTouchesItsRays) {
    QUAT_REQUIRE_GPU(g);
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    VolumetricsScene s = fog_scene(0.0F, depth_at(100.0F));
    // A 4 m cube of dense fog 30 m ahead, left of centre.
    const glm::mat4 world = glm::translate(glm::mat4(1.0F), glm::vec3(-6.0F, 2.0F, -30.0F)) *
                            glm::scale(glm::mat4(1.0F), glm::vec3(2.0F));
    s.volumes.push_back(r::make_fog_volume(world, false, 0.5F, glm::vec3(0.9F), 0.0F, 0.0F));
    HostImage last;
    for (std::uint64_t f = 0; f < 12; ++f) {
        auto out = (*h)->render(s, f, 0.0F);
        ASSERT_OK(out);
        last = out->composite;
    }
    quat::test::dump_ppm(last, "fog_volume", 1.0F);
    // Project the cube's centre (harness camera: 70 deg vertical fov).
    const float aspect = static_cast<float>(s.extent.width) / static_cast<float>(s.extent.height);
    const float tan_half = std::tan(glm::radians(35.0F));
    const float ndc_x = (-6.0F / 30.0F) / (tan_half * aspect);
    const auto x = static_cast<std::uint32_t>((ndc_x * 0.5F + 0.5F) * static_cast<float>(s.extent.width));
    const std::uint32_t y = s.extent.height / 2;
    const glm::vec3 in_volume(last.rgba16f(x, y));
    const glm::vec3 clear(last.rgba16f(s.extent.width - 10, y));
    EXPECT_NEAR(clear.b, k_background.b, 0.01F) << "rays that miss it see the background";
    // 4 m at 0.5 /m: optical depth 2, the volume dominates.
    EXPECT_LT(in_volume.b, 0.5F * k_background.b + 0.9F * k_ambient.b);
    EXPECT_GT(in_volume.r, k_background.r + 0.2F);
}

TEST(GpuVolumetricFog, StableAndDeterministic) {
    QUAT_REQUIRE_GPU(g);
    VolumetricsScene s = fog_scene(0.01F, depth_at(200.0F));
    s.media.sun_radiance = glm::vec3(3.0F);
    s.media.sun_to = glm::normalize(glm::vec3(0.3F, 0.4F, -1.0F));
    std::vector<std::uint8_t> runs[2];
    for (int run = 0; run < 2; ++run) {
        auto h = VolumetricsHarness::create(*g);
        ASSERT_OK(h);
        HostImage prev;
        HostImage last;
        for (std::uint64_t f = 0; f < 10; ++f) {
            auto out = (*h)->render(s, f, 0.0F);
            ASSERT_OK(out);
            prev = last;
            last = out->composite;
        }
        const glm::vec3 a = centre(prev);
        const glm::vec3 b = centre(last);
        EXPECT_LT(glm::length(a - b), 0.01F * glm::length(b)) << "a static view settles";
        runs[run] = last.bytes;
    }
    EXPECT_EQ(runs[0], runs[1]);
}

// Fog lit by the moon (~1e-6 of the daylight scale) under a night
// pre-exposure: its scattering is stored pre-exposed, so it keeps fp16
// precision (sigma_s L unexposed is ~1e-8 here, below fp16's smallest
// subnormal, 6e-8) and composites as the same fog under daylight.
TEST(GpuVolumetricFog, MoonlitFogKeepsPrecisionWhenPreExposed) {
    QUAT_REQUIRE_GPU(g);
    constexpr float k_night = 1.0e-6F;
    const float     d = 150.0F;
    VolumetricsScene s = fog_scene(0.02F, depth_at(d));
    s.media.ambient = k_ambient * k_night;
    s.pre_exposure = 1.0F / k_night;
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    auto out = (*h)->render(s, 0, 0.0F);
    ASSERT_OK(out);
    const glm::vec3 got = centre(out->composite);
    const glm::vec3 want = expected(0.02F, d, 0.9F); // the background is pre-exposed already
    for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(got[k], want[k], 0.02F * want[k] + 2e-3F) << "channel " << k;
    }
}

// The history is kept in the previous frame's pre-exposure and rescaled to
// this frame's: a jump in exposure changes the stored fog at once, with no
// ramp through the temporal blend (which would take ~1 / k_fog_temporal_blend
// frames).
TEST(GpuVolumetricFog, HistoryFollowsAPreExposureChange) {
    QUAT_REQUIRE_GPU(g);
    const float sigma = 0.01F;
    const float d = 200.0F;
    VolumetricsScene s = fog_scene(sigma, depth_at(d));
    s.media.sun_radiance = glm::vec3(3.0F);
    s.media.sun_to = glm::normalize(glm::vec3(0.3F, 0.4F, -1.0F));
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    HostImage settled;
    for (std::uint64_t f = 0; f < 12; ++f) {
        auto out = (*h)->render(s, f, 0.0F);
        ASSERT_OK(out);
        settled = out->composite;
    }
    constexpr float k_jump = 8.0F;
    s.pre_exposure = k_jump;
    auto jumped = (*h)->render(s, 12, 0.0F);
    ASSERT_OK(jumped);
    // The background is the same constant in both frames: compare the fog's
    // own in-scattering.
    const glm::vec3 behind = k_background * std::exp(-sigma * d);
    const glm::vec3 before = centre(settled) - behind;
    const glm::vec3 after = centre(jumped->composite) - behind;
    for (int k = 0; k < 3; ++k) {
        ASSERT_GT(before[k], 0.05F) << "the fog scatters light, channel " << k;
        EXPECT_NEAR(after[k] / before[k], k_jump, 0.03F * k_jump) << "channel " << k;
    }
}

} // namespace
