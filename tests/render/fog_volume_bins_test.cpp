// Local fog volumes binned into R10.1's clustered grid (#212,
// fog_volume_cull.slang): a froxel tests only the volumes whose bounding
// sphere overlaps its cluster. Binning must change nothing but the cost: a
// field of volumes scattered through the view renders bit for bit as it does
// without a grid (every froxel testing every volume), since a froxel's
// cluster list holds every volume that can reach it, in the same order.
// That holds when the index list overflows (a cluster that does not fit
// tests every volume) and beyond the grid's far plane (every volume, up to
// the unbinned cap of 64, which these scenes stay under).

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

// `n` large volumes that each enclose the camera: every one reaches most
// clusters, so a small index list overflows.
[[nodiscard]] VolumetricsScene enclosing_volumes(int n) {
    VolumetricsScene s = quat::test::fog_scene(0.002F, quat::test::depth_at(180.0F));
    for (int i = 0; i < n; ++i) {
        const float fi = static_cast<float>(i);
        glm::mat4 world = glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, 2.0F, -20.0F - fi));
        world = glm::rotate(world, 0.21F * fi, glm::vec3(0.0F, 1.0F, 0.0F));
        world = glm::scale(world, glm::vec3(60.0F + 2.0F * fi, 30.0F, 70.0F + 2.0F * fi));
        s.volumes.push_back(r::make_fog_volume(world, i % 2 == 0, 0.004F + 0.0005F * fi,
                                               glm::vec3(0.9F, 0.8F, 0.7F), 0.3F, 0.1F));
    }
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

[[nodiscard]] std::size_t differing_texels(const HostImage& a, const HostImage& b) {
    std::size_t n = 0;
    for (std::uint32_t y = 0; y < a.extent.height; ++y) {
        for (std::uint32_t x = 0; x < a.extent.width; ++x) {
            if (glm::vec4(a.rgba16f(x, y)) != glm::vec4(b.rgba16f(x, y))) ++n;
        }
    }
    return n;
}

TEST(GpuFogVolumeBins, AnOverflowingIndexListChangesNothing) {
    QUAT_REQUIRE_GPU(g);
    // 40 volumes that each enclose the camera, binned into a list of 256
    // entries: most clusters' lists (up to 40 each over thousands of
    // clusters) cannot fit, so they are marked overflowed and test every
    // volume. Truncated lists instead would drop volumes from whichever
    // clusters reserved last, an order that changes from frame to frame.
    VolumetricsScene s = enclosing_volumes(40);
    const HostImage all = render(*g, s, false);
    s.fog_bin_capacity = 256;
    const HostImage overflowed = render(*g, s, true);
    ASSERT_EQ(all.bytes.size(), overflowed.bytes.size());
    ASSERT_FALSE(all.bytes.empty());
    VolumetricsScene empty = s;
    empty.volumes.clear();
    EXPECT_NE(render(*g, empty, false).bytes, all.bytes)
        << "the volumes do not show; the comparison proves nothing";
    EXPECT_EQ(differing_texels(all, overflowed), 0U)
        << "an overflowing index list changed the fog";
}

TEST(GpuFogVolumeBins, BeyondTheGridsFarPlaneEveryVolumeCounts) {
    QUAT_REQUIRE_GPU(g);
    // The grid ends 20 m out, the volumes reach 170 m: the froxels past it
    // take the unbinned path, and the image is the same.
    VolumetricsScene s = volume_field();
    s.cluster_far_m = 20.0F;
    const HostImage all = render(*g, s, false);
    const HostImage binned = render(*g, s, true);
    ASSERT_EQ(all.bytes.size(), binned.bytes.size());
    ASSERT_FALSE(all.bytes.empty());
    EXPECT_EQ(differing_texels(all, binned), 0U) << "binned fog differs past the grid's far plane";
}

} // namespace

