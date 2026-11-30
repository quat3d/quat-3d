// R27.4 (#222) cost of the analytic height fog on sky pixels, for the
// record (disabled by default; run with --gtest_also_run_disabled_tests).
// The vista case: a camera 2.8 km up over a layer below 450 m, the horizon
// across the middle of a 1920x1080 frame, sky everywhere, so every pixel
// marches the fog on the curved planet (lib/media.slang media_fog_march)
// with the aerial perspective volume on. The frame is rendered with the
// fog and without it; the difference is the fog's cost (the composite's
// march plus the AP volume's fog). Each render is submitted and waited for
// (readback included, the same in both); median of several runs. On
// lavapipe the GPU is the CPU, so wall-clock time is the device time.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "support/expect_ok.hpp"
#include "support/fog_scene.hpp"
#include "support/gpu_context.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;
using quat::test::fog_scene;

[[nodiscard]] VolumetricsScene vista(bool fog) {
    VolumetricsScene s = fog_scene(fog ? 0.00012F : 0.0F, 1.0F); // sky everywhere
    s.extent = {1920, 1080};
    s.camera = {0.0F, 2800.0F, 0.0F};
    s.target = s.camera + glm::vec3(0.0F, -std::tan(glm::radians(1.7F)), -1.0F) * 100.0F;
    s.media.height_falloff = 0.0025F;
    s.media.base_height_m = 450.0F;
    s.media.anisotropy = 0.6F;
    s.media.sun_to = glm::normalize(glm::vec3(0.6F, 0.1F, -0.8F));
    s.media.sun_radiance = glm::vec3(2.0F);
    s.sun_to = s.media.sun_to;
    s.atmosphere = true;
    s.fog_in_ap = fog;
    s.atmosphere_settings.world_origin_altitude_m = 0.0F;
    s.clouds.enabled = false;
    s.clouds.coverage = 0.0F;
    s.clouds.cirrus_coverage = 0.0F;
    return s;
}

} // namespace

TEST(GpuR274Timing, DISABLED_SkyFogMarchOnThisDevice) {
    QUAT_REQUIRE_GPU(g);
    auto h = VolumetricsHarness::create(*g);
    ASSERT_OK(h);
    constexpr int k_runs = 7;
    const auto median_ms = [&](const VolumetricsScene& s) {
        std::vector<double> ms;
        for (int i = 0; i < k_runs + 1; ++i) {
            (*h)->reset_history();
            const auto start = std::chrono::steady_clock::now();
            auto out = (*h)->render(s, 0, 0.0F);
            const auto end = std::chrono::steady_clock::now();
            EXPECT_TRUE(out.has_value());
            if (i > 0) ms.push_back(std::chrono::duration<double, std::milli>(end - start).count());
        }
        std::sort(ms.begin(), ms.end());
        return ms[ms.size() / 2];
    };
    const double off = median_ms(vista(false));
    const double on = median_ms(vista(true));
    std::printf("[R27.4 timing] 1920x1080 horizon from 2.8 km, median of %d runs (ms): "
                "fog off %.1f, fog on %.1f, fog cost %.1f\n",
                k_runs, off, on, on - off);
}
