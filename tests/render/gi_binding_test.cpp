// #495 (the #486 review): every pass that reads the radiance cache binds
// stand-in views when the frame has no cache. Those used to be a full
// fallback IBL set (two cubemaps and a LUT) per pass instance, six of them;
// the passes of one device now share one. And the ray image no longer gets
// transfer-destination usage in production, only for a tracer that fills it
// by copy.

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/voxel_tracer.hpp"
#include "render/gi_synthetic_cache.hpp"
#include "renderer/gi_binding.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace r = engine::renderer;
namespace rd = engine::renderer::detail;

TEST(GpuGiBinding, PassesOfOneDeviceShareOneStandIn) {
    QUAT_REQUIRE_GPU(g);
    auto a = rd::GiBinding::create(g->device, g->allocator);
    ASSERT_OK(a);
    auto b = rd::GiBinding::create(g->device, g->allocator);
    ASSERT_OK(b);
    auto c = rd::GiBinding::create(g->device, g->allocator);
    ASSERT_OK(c);
    ASSERT_NE((*a)->stand_in_view(), VK_NULL_HANDLE);
    EXPECT_EQ((*a)->stand_in_view(), (*b)->stand_in_view());
    EXPECT_EQ((*a)->stand_in_view(), (*c)->stand_in_view());
}

// The stand-in goes with the last pass that holds it; a pass made after that
// gets a working one.
TEST(GpuGiBinding, ANewPassAfterTheLastWasDestroyedGetsAWorkingStandIn) {
    QUAT_REQUIRE_GPU(g);
    {
        auto first = rd::GiBinding::create(g->device, g->allocator);
        ASSERT_OK(first);
    }
    auto later = rd::GiBinding::create(g->device, g->allocator);
    ASSERT_OK(later);
    EXPECT_NE((*later)->stand_in_view(), VK_NULL_HANDLE);
}

TEST(GpuGiBinding, OnlyATracerThatCopiesDeclaresTransferUsageForTheRays) {
    QUAT_REQUIRE_GPU(g);
    auto voxels = r::VoxelTracer::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(voxels);
    EXPECT_FALSE((*voxels)->fills_rays_by_copy()) << "compute stores need no transfer usage";
    quat::test::gi::UploadTracer upload(*g, [](const glm::vec3&, int, std::uint32_t) {
        return glm::vec4(0.0F);
    });
    EXPECT_TRUE(upload.fills_rays_by_copy());
}

} // namespace
