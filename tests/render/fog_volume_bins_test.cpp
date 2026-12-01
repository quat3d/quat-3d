// Local fog volumes binned into R10.1's clustered grid (#212,
// fog_volume_cull.slang): a froxel tests only the volumes whose bounding
// sphere overlaps its cluster. Binning must change nothing but the cost: a
// field of volumes scattered through the view renders bit for bit as it does
// without a grid (every froxel testing every volume), since a froxel's
// cluster list holds every volume that can reach it, in the same order.

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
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

[[nodiscard]] VolumetricsScene volume_field() {
    VolumetricsScene s = quat::test::fog_scene(0.002F, quat::test::depth_at(180.0F));
    // 48 boxes and ellipsoids from 6 m to 170 m ahead, across the view and
    // around the camera (one encloses it), of several sizes and rotations.
    for (int i = 0; i < 48; ++i) {
        const float fi = static_cast<float>(i);
        const float z = -6.0F - 3.5F * fi;
        const float x = 0.6F * z * (static_cast<float>((i * 7) % 11) / 10.0F - 0.5F);
        const float y = 2.0F + 0.25F * z * (static_cast<float>((i * 5) % 7) / 6.0F - 0.5F);
        const float size = 1.0F + static_cast<float>(i % 5);
        glm::mat4 world = glm::translate(glm::mat4(1.0F), glm::vec3(x, y, z));
        world = glm::rotate(world, 0.37F * fi, glm::normalize(glm::vec3(0.3F, 1.0F, 0.2F)));
        world = glm::scale(world, glm::vec3(size, 0.6F * size, 1.4F * size));
        s.volumes.push_back(r::make_fog_volume(world, i % 2 == 1, 0.05F + 0.01F * (fi / 8.0F),
                                               glm::vec3(0.9F, 0.8F, 0.7F), 0.3F, 0.1F));
    }
    s.volumes.push_back(r::make_fog_volume(
        glm::scale(glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 2.0F, 0.0F)), glm::vec3(3.0F)),
        true, 0.02F, glm::vec3(0.8F), 0.5F, 0.0F));
    return s;
}

[[nodiscard]] HostImage render(quat::test::GpuContext& g, VolumetricsScene s, bool binned) {
    s.cluster_fog_volumes = binned;
    auto h = VolumetricsHarness::create(g);
    EXPECT_TRUE(h.has_value());
    HostImage last;
    if (!h) return last;
    for (std::uint64_t f = 0; f < 3; ++f) {
        auto out = (*h)->render(s, f, 0.0F);
        EXPECT_TRUE(out.has_value());
        if (!out) return last;
        last = out->composite;
    }
    return last;
}

TEST(GpuFogVolumeBins, BinningChangesNothingButTheCost) {
    QUAT_REQUIRE_GPU(g);
    const VolumetricsScene s = volume_field();
    const HostImage all = render(*g, s, false);
    const HostImage binned = render(*g, s, true);
    ASSERT_EQ(all.bytes.size(), binned.bytes.size());
    ASSERT_FALSE(all.bytes.empty());
    // The volumes are in the image (a control: without them it differs).
    VolumetricsScene empty = s;
    empty.volumes.clear();
    const HostImage none = render(*g, empty, false);
    EXPECT_NE(none.bytes, all.bytes) << "the volumes do not show; the comparison proves nothing";
    std::size_t differing = 0;
    for (std::uint32_t y = 0; y < all.extent.height; ++y) {
        for (std::uint32_t x = 0; x < all.extent.width; ++x) {
            if (glm::vec4(all.rgba16f(x, y)) != glm::vec4(binned.rgba16f(x, y))) ++differing;
        }
    }
    EXPECT_EQ(differing, 0U) << "binned fog differs from testing every volume";
}

} // namespace
