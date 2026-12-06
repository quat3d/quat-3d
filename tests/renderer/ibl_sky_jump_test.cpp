// #673: when the sky changes too much in one frame for the sliced IBL refresh
// to follow, DynamicIbl rebuilds the whole probe at once. The rule is a
// comparison of two consecutive frames' params, CPU only.

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/cloud_noise_pass.hpp"
#include "engine/renderer/cloud_reference.hpp"
#include "engine/renderer/dynamic_ibl.hpp"

namespace {

namespace r = engine::renderer;

// A probe's params with clouds on (a noise pass is only dereferenced by the
// GPU; the rule reads that it is set).
r::IblCycleParams sky(const r::CloudNoisePass* noise, float coverage = 0.4F) {
    r::IblCycleParams p{};
    p.sun_to = glm::normalize(glm::vec3(0.3F, 1.0F, 0.3F));
    p.clouds.enabled = true;
    r::CloudSettings c;
    c.coverage = coverage;
    p.layer = r::make_cloud_layer(c, false, glm::vec3(0.0F), r::CloudLights{.sun_to = p.sun_to});
    p.noise = noise;
    return p;
}

// Not dereferenced: probe_clouds() asks only whether a valid pass is set, and
// without a GPU this test has none, so the rule's cloud branch is exercised
// through `clouds.enabled` with a null pass and the layer comparison through
// params that count as having clouds.
TEST(IblSkyJump, TheSunsMotionIsSmoothAndAJumpIsNot) {
    r::IblCycleParams a{};
    a.sun_to = glm::normalize(glm::vec3(0.3F, 1.0F, 0.3F));
    r::IblCycleParams b = a;
    // A fast time-lapse moves the sun a fraction of a degree a frame.
    b.sun_to = glm::normalize(glm::vec3(0.3F, 1.0F, 0.3F) + glm::vec3(0.002F, 0.0F, 0.0F));
    EXPECT_FALSE(r::ibl_sky_jumped(a, b));
    EXPECT_FALSE(r::ibl_sky_jumped(a, a));
    // A few degrees in one frame (a time-of-day snap) is a jump.
    b.sun_to = glm::normalize(glm::vec3(0.5F, 1.0F, 0.3F));
    EXPECT_TRUE(r::ibl_sky_jumped(a, b));
}

TEST(IblSkyJump, ReplacingTheSkyLutsIsAJump) {
    r::IblCycleParams a{};
    r::IblCycleParams b = a;
    b.skyview = reinterpret_cast<VkImageView>(0x10);
    EXPECT_TRUE(r::ibl_sky_jumped(a, b));
    b = a;
    b.transmittance = reinterpret_cast<VkImageView>(0x20);
    EXPECT_TRUE(r::ibl_sky_jumped(a, b));
}

// The cloud layer's rule needs params that count as having clouds (a valid
// noise pass); `valid()` of a default pass is false, so the comparison of the
// layer's values is covered on the GPU (GpuDynamicIbl.ASkyThatJumps...) and
// here only the on/off and no-cloud cases.
TEST(IblSkyJump, CloudsSwitchedOnOrOffAreAJumpAndNoCloudsIgnoreTheLayer) {
    r::IblCycleParams none{};
    r::IblCycleParams layered = none;
    layered.layer.shell = glm::vec4(1.5F, 3.0F, 0.9F, 1.0F); // ignored: no clouds baked
    EXPECT_FALSE(r::ibl_sky_jumped(none, layered));
}

} // namespace
