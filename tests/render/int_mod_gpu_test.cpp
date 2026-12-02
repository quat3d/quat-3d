// lib/int_mod.slang on the GPU (#389): euclid_mod matches the CPU's
// Euclidean remainder for negative values and the extremes of int (INT_MIN,
// INT_MAX, +-n edges, n up to INT_MAX), with the divisor read at run time
// (as the probe volume reads its counts from a constant buffer). The same
// dispatch records the plain signed `a % n` (OpSRem). That result is reported,
// not asserted: the NVIDIA L4 driver (620.70.06) returned 3 for -1 % 12 in the
// lighting pass, so this test doubles as the standalone repro for a driver
// report. Needs slangc (skips without it).

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/shader_compiler.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace rhi = engine::rhi;

constexpr int k_sweep = 81; // a = -40 .. 40
constexpr int k_count = 96; // the sweep, then the extremes for this n (padded)

// g_io[0] = n, g_io[1 + i] = a_i (written by the host, so neither is a
// compile-time constant); the shader writes g_io[1 + k_count + i] =
// euclid_mod(a_i, n) and g_io[1 + 2 k_count + i] = a_i % n.
constexpr const char* k_source = R"(import int_mod;
[[vk::binding(0)]] RWStructuredBuffer<int> g_io;
[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= 96u) return;
    int n = g_io[0];
    int a = g_io[1 + tid.x];
    g_io[1 + 96 + tid.x] = euclid_mod(a, n);
    g_io[1 + 2 * 96 + tid.x] = a % n;
}
)";

// The Euclidean remainder for n > 0 (no overflow: INT_MIN % n is defined).
int cpu_euclid(int a, int n) {
    const int r = a % n; // C++: truncating, sign of a
    return r < 0 ? r + n : r;
}

// The sweep and the extremes of int and of n.
std::array<std::int32_t, k_count> inputs_for(int n) {
    constexpr int lo = std::numeric_limits<int>::min();
    constexpr int hi = std::numeric_limits<int>::max();
    std::array<std::int32_t, k_count> a{};
    for (int i = 0; i < k_sweep; ++i) a[static_cast<std::size_t>(i)] = i - 40;
    const std::array<int, 11> extremes{lo, lo + 1, hi, hi - 1, -n, -n - 1, -n + 1, n, n - 1,
                                       -2 * (n % 1000) - 1, 0};
    for (std::size_t i = 0; i < extremes.size(); ++i) a[k_sweep + i] = extremes[i];
    return a;
}

void compute_to_host_barrier(VkCommandBuffer cmd) {
    VkMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

TEST(GpuIntMod, EuclidModMatchesTheCpuForNegativeValues) {
    QUAT_REQUIRE_GPU(g);
    if (!rhi::find_slangc()) GTEST_SKIP() << "slangc not found (QUAT_SLANGC / PATH)";

    quat::test::TempDir root("int_mod_gpu");
    const fs::path src = root.path() / "shaders";
    const fs::path out = root.path() / "cooked";
    fs::create_directories(src);
    fs::create_directories(out);
    const fs::path source = src / "int_mod_probe.slang";
    {
        std::ofstream f(source, std::ios::binary | std::ios::trunc);
        f << k_source;
    }
    auto compiler = rhi::ShaderCompiler::create(
        {{}, src, fs::path(QUAT_SHADER_SOURCE_DIR) / "lib", out, {}});
    ASSERT_OK(compiler);
    const rhi::ShaderCompileResult compiled = compiler->compile(source);
    ASSERT_TRUE(compiled.ok) << compiled.diagnostics;

    auto cache = rhi::PipelineCache::create(g->device);
    ASSERT_OK(cache);
    const rhi::DescriptorBufferFunctions fns =
        rhi::DescriptorBufferFunctions::load(g->device.handle());
    ASSERT_TRUE(fns.valid());
    const std::array<rhi::DescriptorBinding, 1> bindings = {rhi::DescriptorBinding{
        0, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}};
    auto layout = rhi::DescriptorSetLayout::create(g->device, fns, bindings);
    ASSERT_OK(layout);
    auto shader = cache->load((out / "int_mod_probe.spv").string());
    ASSERT_OK(shader);
    const VkDescriptorSetLayout set_layout = layout->handle();
    rhi::ComputePipeline::CreateInfo info{};
    info.shader = *shader;
    info.set_layouts = {&set_layout, 1};
    auto pipeline = cache->create_compute_pipeline(info);
    ASSERT_OK(pipeline);

    constexpr VkDeviceSize bytes = sizeof(std::int32_t) * (1 + 3 * k_count);
    auto buffer = g->allocator.create_buffer(
        bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    ASSERT_OK(buffer);
    auto descriptors = rhi::DescriptorBuffer::create(g->device, g->allocator, fns, *layout);
    ASSERT_OK(descriptors);
    descriptors->write_storage_buffer(0, rhi::buffer_device_address(g->device.handle(), *buffer),
                                      bytes);

    std::ostringstream report;
    for (const int n : {12, 7, 1, 1 << 20, std::numeric_limits<int>::max()}) {
        std::array<std::int32_t, 1 + 3 * k_count> io{};
        io[0] = n;
        const std::array<std::int32_t, k_count> in = inputs_for(n);
        std::copy(in.begin(), in.end(), io.begin() + 1);
        std::memcpy(buffer->mapped(), io.data(), sizeof(io));
        ASSERT_OK(buffer->flush());
        ASSERT_OK(quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline->handle());
            descriptors->bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline->layout(), 0);
            vkCmdDispatch(cmd, 2, 1, 1);
            compute_to_host_barrier(cmd);
        }));
        ASSERT_OK(buffer->invalidate_mapped());
        std::memcpy(io.data(), buffer->mapped(), sizeof(io));
        int raw_wrong = 0;
        std::string first_wrong;
        for (std::size_t ui = 0; ui < k_count; ++ui) {
            const int a = in[ui];
            EXPECT_EQ(io[1 + k_count + ui], cpu_euclid(a, n))
                << "euclid_mod(" << a << ", " << n << ")";
            const int raw = io[1 + 2 * k_count + ui];
            if (raw != a % n) {
                if (raw_wrong++ == 0) {
                    first_wrong = std::to_string(a) + " % " + std::to_string(n) + " = " +
                                  std::to_string(raw);
                }
            }
        }
        report << " n=" << n << ": " << raw_wrong << " wrong"
               << (raw_wrong > 0 ? " (e.g. " + first_wrong + ")" : "") << ";";
    }
    // Driver behaviour, not the engine's: reported for the record.
    RecordProperty("signed_rem", report.str());
    std::printf("[ INFO ] signed %% (OpSRem) on this device:%s\n", report.str().c_str());
}

} // namespace
