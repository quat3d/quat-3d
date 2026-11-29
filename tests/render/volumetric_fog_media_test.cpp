// Froxel and analytic height fog (R13.3) against CPU references for the
// media and lights the closed-form tests do not reach:
//  - a height fog with a falloff whose base height the view ray crosses
//    beyond the froxel grid, from above (looking down into a valley) and
//    from below (looking up out of it): the analytic continuation must split
//    the ray at the base, where the medium changes from constant to
//    exponential;
//  - fog lit by a night-baked IBL probe, whose maps keep their exponent in
//    alpha (R22.2.1): the fog's ambient must be the decoded irradiance.
// Both scenes are lit by an ambient only, so the composite is
// B T + albedo A (1 - T) (support/fog_scene.hpp) and only T depends on the
// medium.

#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/dynamic_ibl.hpp"
#include "engine/renderer/fog_pass.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/photometry.hpp"
#include "support/expect_ok.hpp"
#include "support/fog_scene.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

namespace r = engine::renderer;
using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;

// Tolerance of a composite value v: the froxel grid's slicing and the fp16
// storage of the volumes and the HDR (~1e-3 relative) stay within 2 %, as in
// UniformMediumMatchesClosedForm.
[[nodiscard]] float tolerance(float v) {
    return 0.02F * v + 2e-3F;
}

// A wall seen along a ray tilted by `dir_y` from a camera at `height`, with a
// short froxel grid so the analytic fog carries most of the ray.
[[nodiscard]] VolumetricsScene crossing_scene(float height, float dir_y, float base, float wall_m) {
    VolumetricsScene s = quat::test::fog_scene(0.004F, 0.0F);
    s.camera = {0.0F, height, 0.0F};
    const float horizontal = std::sqrt(1.0F - dir_y * dir_y);
    s.target = s.camera + glm::vec3(0.0F, dir_y, -horizontal) * 10.0F;
    s.media.height_falloff = 0.03F;
    s.media.base_height_m = base;
    s.media.max_distance_m = 50.0F;
    s.scene_depth = quat::test::depth_at(wall_m);
    return s;
}

void expect_matches_reference(quat::test::GpuContext& g, const VolumetricsScene& s,
                              const char* what) {
    auto h = VolumetricsHarness::create(g);
    ASSERT_OK(h);
    auto out = (*h)->render(s, 0, 0.0F);
    ASSERT_OK(out);
    const glm::vec3 got = quat::test::centre(out->composite);
    const glm::vec3 want = quat::test::ambient_fog_reference(s, s.media.ambient);
    for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(got[k], want[k], tolerance(want[k])) << what << ", channel " << k;
    }
}

} // namespace

// Looking down from 20 m above the base: the ray enters the constant layer
// 100 m out, past the 50 m grid. Integrating the exponential through the
// base instead would put ~3x the optical depth on the ray.
TEST(GpuVolumetricFog, AnalyticFogSplitsAtTheBaseGoingDown) {
    QUAT_REQUIRE_GPU(g);
    expect_matches_reference(*g, crossing_scene(20.0F, -0.2F, 0.0F, 300.0F), "descending");
}

// Looking up from the valley floor, 30 m under the base: the ray leaves the
// constant layer 150 m out. Thinning from the start would miss that layer.
TEST(GpuVolumetricFog, AnalyticFogSplitsAtTheBaseGoingUp) {
    QUAT_REQUIRE_GPU(g);
    expect_matches_reference(*g, crossing_scene(0.0F, 0.2F, 30.0F, 300.0F), "ascending");
}

// Fog lit by a night IBL probe: the stored texels are ~1 with an exponent of
// about -26 in alpha. The fog's ambient must be the decoded irradiance (the
// mean of the zenith and nadir directions), not the stored value.
TEST(GpuVolumetricFog, NightIblAmbientIsDecoded) {
    QUAT_REQUIRE_GPU(g);
    namespace ph = r::photometry;
    auto atmos = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(atmos);
    r::IblCycleParams p{};
    p.sun_to = glm::normalize(glm::vec3(0.0F, -0.64F, -0.77F)); // 40 deg below the horizon
    p.clouds.enabled = false;
    r::SkyLights lights;
    lights.night_irradiance = ph::k_night_sky_floor_lux / ph::k_sun_reference_lux;
    ASSERT_OK(atmos->ensure_skyview(p.sun_to, lights));
    p.skyview = atmos->skyview_view();
    p.transmittance = atmos->transmittance_view();
    auto probe = r::DynamicIbl::create(g->device, g->allocator, g->cache, g->shader_dir, p);
    ASSERT_OK(probe);

    // The cube's +Y / -Y face centres (the four texels around the centre,
    // decoded), as fog_ambient samples them.
    constexpr std::uint32_t n = r::ibl_irradiance_size;
    auto face_centre = [&](std::uint32_t face) -> glm::vec3 {
        auto texels = quat::test::read_rgba16f(*g, probe->front_irradiance_image(), 0, face, n, n);
        EXPECT_TRUE(texels.has_value());
        if (!texels) return glm::vec3(0.0F);
        glm::vec3 sum(0.0F);
        for (std::uint32_t y = n / 2 - 1; y <= n / 2; ++y) {
            for (std::uint32_t x = n / 2 - 1; x <= n / 2; ++x) {
                const glm::vec4 t = (*texels)[static_cast<std::size_t>(y) * n + x];
                EXPECT_LT(t.a, -20.0F) << "the probe was not baked at night";
                sum += glm::vec3(t) * std::exp2(t.a);
            }
        }
        return sum * 0.25F;
    };
    const glm::vec3 ambient = 0.5F * (face_centre(2) + face_centre(3));
    const float luma = glm::dot(ambient, glm::vec3(0.2126F, 0.7152F, 0.0722F));
    ASSERT_GT(luma, 0.0F);

    VolumetricsScene s = quat::test::fog_scene(0.01F, quat::test::depth_at(150.0F));
    s.media.ambient = glm::vec3(0.0F);
    s.media.ibl_intensity = 1.0F;
    s.irradiance = probe->views().irradiance;
    s.pre_exposure = 1.0F / luma; // the ambient composites at ~1, as auto exposure would show it
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    auto out = (*h)->render(s, 0, 0.0F);
    ASSERT_OK(out);
    const glm::vec3 got = quat::test::centre(out->composite);
    const glm::vec3 want = quat::test::ambient_fog_reference(s, ambient);
    for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(got[k], want[k], tolerance(want[k])) << "channel " << k;
    }
}
