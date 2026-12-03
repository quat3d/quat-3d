// GPU det_float (#425): lib/det_float.slang, loaded as the vista kernels load
// it (strict float: NoContraction, plus the float-controls modes the device
// offers), gives the bits of src/terrain/det_float.cpp on every input. The
// vista tile tests hold the mirror only over the inputs one tile produces;
// this covers the functions' whole ranges, and says at once whether a device
// difference is in det_float or elsewhere.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/driver_info.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "renderer/compute_kernel.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "terrain/det_float.hpp"

namespace {

namespace detf = engine::terrain::detf;
namespace rhi = engine::rhi;
namespace rd = engine::renderer::detail;

constexpr std::uint32_t k_count = 1U << 16U;

struct ProbePush {
    std::uint32_t count = 0;
    std::uint32_t pad[3] = {};
};

// Deterministic inputs over the ranges the vista uses: x in [0, 1], e in
// [1, 4], the gully phase in [-20, 20], w across 2^+-30.
[[nodiscard]] std::vector<float> probe_inputs() {
    std::vector<float> in(4 * static_cast<std::size_t>(k_count));
    std::uint32_t state = 12345U;
    const auto unit = [&] {
        state = state * 1664525U + 1013904223U;
        return static_cast<float>(state >> 8U) * (1.0F / 16777216.0F);
    };
    for (std::uint32_t i = 0; i < k_count; ++i) {
        float* v = &in[4 * static_cast<std::size_t>(i)];
        v[0] = unit();
        v[1] = 1.0F + 3.0F * unit();
        v[2] = 40.0F * unit() - 20.0F;
        v[3] = std::ldexp(1.0F + unit(), static_cast<int>(i % 61U) - 30);
    }
    return in;
}

// The CPU's outputs, laid out as det_float_probe.slang writes them.
[[nodiscard]] std::vector<float> cpu_outputs(const std::vector<float>& in) {
    std::vector<float> out(8 * static_cast<std::size_t>(k_count));
    for (std::uint32_t i = 0; i < k_count; ++i) {
        const float* v = &in[4 * static_cast<std::size_t>(i)];
        float* o = &out[8 * static_cast<std::size_t>(i)];
        detf::sincos(v[2], o[0], o[1]);
        o[2] = detf::pow01(v[0], v[1]);
        detf::pow01_pair(v[0], v[1], o[7], o[3]);
        o[4] = detf::rcp(v[3]);
        o[5] = detf::rsqrt(v[3]);
        o[6] = detf::smoothstep(0.08F, 0.6F, v[0]);
    }
    return out;
}

[[nodiscard]] std::size_t differing_words(const std::vector<float>& a, const std::vector<float>& b) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::memcmp(&a[i], &b[i], sizeof(float)) != 0) ++n;
    }
    return n;
}

} // namespace

TEST(GpuDetFloat, MatchesTheCpuBitForBit) {
    QUAT_REQUIRE_GPU(g);
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(g->device.handle());
    ASSERT_TRUE(fns.valid());
    const std::array<rhi::BindingRequest, 2> bindings{{
        {"g_in", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    }};
    auto kernel = rd::build_compute_kernel(g->device, fns, g->cache, g->shader_dir,
                                           "det_float_probe", bindings, sizeof(ProbePush),
                                           "det float probe", "compute_main", true);
    ASSERT_OK(kernel);
    auto set = rd::make_descriptor(g->device, g->allocator, fns, *kernel);
    ASSERT_OK(set);

    const std::vector<float> in = probe_inputs();
    const auto host_buffer = [&](VkDeviceSize bytes) {
        return g->allocator.create_buffer(
            bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    };
    const VkDeviceSize in_bytes = in.size() * sizeof(float);
    const VkDeviceSize out_bytes = 2 * in_bytes;
    auto in_buf = host_buffer(in_bytes);
    auto out_buf = host_buffer(out_bytes);
    ASSERT_OK(in_buf);
    ASSERT_OK(out_buf);
    std::memcpy(in_buf->mapped(), in.data(), in_bytes);
    ASSERT_OK(in_buf->flush());
    set->write_storage_buffer(kernel->slots[0], rhi::buffer_device_address(g->device.handle(), *in_buf),
                              in_bytes);
    set->write_storage_buffer(kernel->slots[1],
                              rhi::buffer_device_address(g->device.handle(), *out_buf), out_bytes);

    ProbePush push;
    push.count = k_count;
    ASSERT_OK(quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
        kernel->dispatch(cmd, *set, &push, rd::groups_of(k_count, 64), 1, 1);
        VkMemoryBarrier2 to_host{};
        to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        to_host.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        to_host.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &to_host;
        vkCmdPipelineBarrier2(cmd, &dep);
    }));
    ASSERT_OK(out_buf->invalidate_mapped());
    std::vector<float> gpu(2 * in.size());
    std::memcpy(gpu.data(), out_buf->mapped(), out_bytes);

    const std::vector<float> cpu = cpu_outputs(in);
    const std::size_t differ = differing_words(gpu, cpu);
    // Printed on every device: on MoltenVK, where vista tiles are not exact
    // (#448), this tells whether det_float itself differs or the rest of
    // vista_height does.
    std::printf("[det float] %zu of %zu outputs differ from det_float.cpp\n", differ, gpu.size());

    // Negative control: the comparison sees a one-ULP change of the inputs,
    // so the zero above is not a comparison that cannot fail.
    std::vector<float> nudged = in;
    for (float& v : nudged) v = std::nextafter(v, 2.0F * v + 1.0F);
    const std::size_t control = differing_words(gpu, cpu_outputs(nudged));
    EXPECT_GT(control, gpu.size() / 2) << "a one-ULP input change went unnoticed";

    // Metal is unverified (#448): measured there, required everywhere else.
    if (differ != 0 && engine::rhi::query_driver_info(g->device.physical_device()).driver_id ==
                           VK_DRIVER_ID_MOLTENVK) {
        GTEST_SKIP() << differ << " of " << gpu.size()
                     << " outputs differ from det_float.cpp on MoltenVK (#448)";
    }
    EXPECT_EQ(differ, 0U) << "of " << gpu.size() << " outputs differ from det_float.cpp";
}
