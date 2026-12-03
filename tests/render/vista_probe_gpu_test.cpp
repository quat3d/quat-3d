// The vista refinement's two stages on the GPU, each on its own (#448):
// vista_detail (the warped, derivative-damped ridged detail) and
// vista_gullies (the gully filter) of lib/terrain_vista_common.slang, loaded
// strict as the vista kernels are, against src/terrain/vista_synth.cpp bit
// for bit over synthetic inputs, negative cells included.
//
// The tile tests see the height only, and with gullies off the height never
// depends on vista_detail's gradient. So a device whose tiles differ only with
// gullies on (MoltenVK, #448) can go wrong either in that gradient or in the
// gully filter itself; these probes say which (on CI's MoltenVK device: the
// gully filter, #490), and gully_point checks its integer part (cell index ->
// hash -> jittered point) on its own. With the filter in scalar lanes they are
// required on every device, MoltenVK included. Only the reproduction of the
// Metal fault (mode 4, the former float2 gully_point) prints and skips there.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/driver_info.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/terrain/generator.hpp"
#include "engine/terrain/vista_synth.hpp"
#include "engine/terrain/world_map.hpp"
#include "renderer/compute_kernel.hpp"
#include "renderer/terrain_vista_layout.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "terrain/noise.hpp"
#include "terrain/vista_eval.hpp"

namespace {

namespace rhi = engine::rhi;
namespace rd = engine::renderer::detail;
namespace t = engine::terrain;
namespace tv = engine::renderer::terrain_vista;

constexpr std::uint32_t k_count = 1U << 16U;

struct ProbePush {
    std::uint32_t count = 0;
    std::uint32_t mode = 0; // 0 detail, 1 gullies, 2 gully_point, 3 its steps, 4 float2 form
    std::uint32_t pad[2] = {};
};

[[nodiscard]] t::TerrainParams probe_params() {
    t::TerrainParams p;
    p.synthesis = t::Synthesis::vista;
    p.resolution = 129;
    p.tile_size_m = 4096.0F;
    p.base_frequency = 3.0F;
    p.vista.gullies = 0.5F;
    return p;
}

// Deterministic inputs, laid out as vista_probe.slang reads them.
[[nodiscard]] std::vector<float> probe_inputs(std::uint32_t mode) {
    std::vector<float> in(8 * static_cast<std::size_t>(k_count));
    // Mode 4 reads mode 2's inputs: those on which #448's kernel failed.
    std::uint32_t state = 777U + (mode == 4 ? 2U : mode);
    const auto unit = [&] {
        state = state * 1664525U + 1013904223U;
        return static_cast<float>(state >> 8U) * (1.0F / 16777216.0F);
    };
    for (std::uint32_t i = 0; i < k_count; ++i) {
        float* v = &in[8 * static_cast<std::size_t>(i)];
        if (mode == 0) {
            v[0] = 2600.0F * unit();          // world height
            v[1] = 3.0F * unit() - 1.5F;      // world grad
            v[2] = 3.0F * unit() - 1.5F;
            v[3] = unit();                    // uplift
            v[4] = unit();                    // ridge
            v[5] = unit();                    // drainage
            // Tile-lattice indices on both sides of 0, whole and fractional.
            v[6] = std::floor(1600.0F * unit() - 800.0F) + (i % 4U == 0U ? 0.5F : 0.0F);
            v[7] = std::floor(1600.0F * unit() - 800.0F);
        } else if (mode >= 2) {
            // Whole cell indices on both sides of 0, the three octaves at
            // their wavelengths.
            v[0] = std::floor(80.0F * unit() - 40.0F);
            v[1] = std::floor(80.0F * unit() - 40.0F);
            v[2] = static_cast<float>(i % 3U);
            v[3] = 1280.0F / static_cast<float>(1U << (i % 3U));
        } else {
            v[0] = 40000.0F * unit() - 20000.0F; // local m, negative cells too
            v[1] = 40000.0F * unit() - 20000.0F;
            v[2] = 2600.0F * unit();             // height
            // Gradients from flat (below the 1e-8 cut-off) to steep.
            const float scale = i % 16U == 0U ? 1e-5F : 2.0F;
            v[4] = scale * (2.0F * unit() - 1.0F);
            v[5] = scale * (2.0F * unit() - 1.0F);
        }
    }
    return in;
}

// The CPU's outputs (height, grad, drainage), as vista_probe.slang writes them.
[[nodiscard]] std::vector<float> cpu_outputs(std::uint32_t mode, const std::vector<float>& in) {
    const t::TerrainParams p = probe_params();
    const t::VistaShape k = t::vista_shape(p, t::WorldMap{});
    const t::detail::GradientNoise noise(t::noise_permutation(p.seed));
    std::vector<float> out(4 * static_cast<std::size_t>(k_count));
    for (std::uint32_t i = 0; i < k_count; ++i) {
        const float* v = &in[8 * static_cast<std::size_t>(i)];
        float* o = &out[4 * static_cast<std::size_t>(i)];
        if (mode == 0) {
            t::WorldSample w;
            w.height = v[0];
            w.grad = glm::vec2(v[1], v[2]);
            w.uplift = v[3];
            w.ridge = v[4];
            w.drainage = v[5];
            const t::detail::VistaTexel r = t::detail::vista_detail(noise, k, w, glm::vec2(v[6], v[7]));
            o[0] = r.height;
            o[1] = r.grad.x;
            o[2] = r.grad.y;
            o[3] = r.drainage;
        } else if (mode >= 2) {
            const glm::vec2 c(v[0], v[1]);
            const auto octave = static_cast<std::uint32_t>(v[2]);
            const std::uint32_t h0 =
                t::detail::hash_u32(static_cast<std::uint32_t>(static_cast<std::int32_t>(c.x)) * 73856093U ^
                                    static_cast<std::uint32_t>(static_cast<std::int32_t>(c.y)) * 19349663U ^
                                    octave * 83492791U);
            const glm::vec2 jitter(t::detail::hash_unit(h0),
                                   t::detail::hash_unit(t::detail::hash_u32(h0)));
            if (mode == 2 || mode == 4) {
                const glm::vec2 pt = t::detail::gully_point(c, octave, v[3]);
                o[0] = pt.x;
                o[1] = pt.y;
                o[2] = mode == 2 ? jitter.x : 0.0F;
                o[3] = mode == 2 ? jitter.y : 0.0F;
            } else {
                const glm::vec2 s = c + 0.1F;
                const glm::vec2 u = s + 0.8F * jitter;
                o[0] = s.x;
                o[1] = s.y;
                o[2] = u.x;
                o[3] = u.y;
            }
        } else {
            float height = v[2];
            glm::vec2 grad(v[4], v[5]);
            t::detail::vista_gullies(k, glm::vec2(v[0], v[1]), height, grad);
            o[0] = height;
            o[1] = grad.x;
            o[2] = grad.y;
            o[3] = 0.0F;
        }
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

// known_to_differ_on_moltenvk: a reproduction of the Metal fault, which reports
// and skips there instead of failing.
void check_stage(std::uint32_t mode, const char* name, bool known_to_differ_on_moltenvk = false) {
    QUAT_REQUIRE_GPU(g);
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(g->device.handle());
    ASSERT_TRUE(fns.valid());
    const std::array<rhi::BindingRequest, 4> bindings{{
        {"g_shape", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_perm", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_in", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    }};
    auto kernel = rd::build_compute_kernel(g->device, fns, g->cache, g->shader_dir, "vista_probe",
                                           bindings, sizeof(ProbePush), "vista probe",
                                           "compute_main", true);
    ASSERT_OK(kernel);
    auto set = rd::make_descriptor(g->device, g->allocator, fns, *kernel);
    ASSERT_OK(set);

    const t::TerrainParams p = probe_params();
    const tv::VistaShapeGpu shape = tv::shape_uniforms(t::vista_shape(p, t::WorldMap{}), 0);
    const std::array<std::uint8_t, 256> table = t::noise_permutation(p.seed);
    std::array<std::uint32_t, 512> perm{};
    for (std::size_t i = 0; i < 512; ++i) perm[i] = table[i % 256];
    const std::vector<float> in = probe_inputs(mode);

    const auto host_buffer = [&](VkDeviceSize bytes) {
        return g->allocator.create_buffer(
            bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    };
    const VkDeviceSize in_bytes = in.size() * sizeof(float);
    const VkDeviceSize out_bytes = in_bytes / 2;
    auto shape_buf = host_buffer(sizeof(shape));
    auto perm_buf = host_buffer(sizeof(perm));
    auto in_buf = host_buffer(in_bytes);
    auto out_buf = host_buffer(out_bytes);
    ASSERT_OK(shape_buf);
    ASSERT_OK(perm_buf);
    ASSERT_OK(in_buf);
    ASSERT_OK(out_buf);
    std::memcpy(shape_buf->mapped(), &shape, sizeof(shape));
    std::memcpy(perm_buf->mapped(), perm.data(), sizeof(perm));
    std::memcpy(in_buf->mapped(), in.data(), in_bytes);
    ASSERT_OK(shape_buf->flush());
    ASSERT_OK(perm_buf->flush());
    ASSERT_OK(in_buf->flush());
    const VkDevice dev = g->device.handle();
    set->write_storage_buffer(kernel->slots[0], rhi::buffer_device_address(dev, *shape_buf),
                              sizeof(shape));
    set->write_storage_buffer(kernel->slots[1], rhi::buffer_device_address(dev, *perm_buf),
                              sizeof(perm));
    set->write_storage_buffer(kernel->slots[2], rhi::buffer_device_address(dev, *in_buf), in_bytes);
    set->write_storage_buffer(kernel->slots[3], rhi::buffer_device_address(dev, *out_buf),
                              out_bytes);

    ProbePush push;
    push.count = k_count;
    push.mode = mode;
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
    std::vector<float> gpu(in.size() / 2);
    std::memcpy(gpu.data(), out_buf->mapped(), out_bytes);

    const std::vector<float> cpu = cpu_outputs(mode, in);
    const std::size_t differ = differing_words(gpu, cpu);
    // The outputs compared: height + grad for the stages (the 4th is the
    // drainage, or 0), all four lanes for gully_point and its steps.
    const std::size_t lanes = mode >= 2 ? 4 : 3;
    std::size_t texels = 0;
    std::array<double, 4> worst{}; // largest |GPU - CPU| of each output lane
    for (std::size_t i = 0; i < gpu.size(); i += 4) {
        if (std::memcmp(&gpu[i], &cpu[i], lanes * sizeof(float)) != 0) ++texels;
        for (std::size_t c = 0; c < 4; ++c) {
            worst[c] = std::max(worst[c], std::abs(static_cast<double>(gpu[i + c]) - cpu[i + c]));
        }
    }
    // The size says rounding (ULPs) from a wrong branch or cell (metres).
    std::printf("[vista probe] %s: %zu of %u inputs differ (%zu output words); largest "
                "difference per lane %.3g, %.3g, %.3g, %.3g\n",
                name, texels, k_count, differ, worst[0], worst[1], worst[2], worst[3]);

    // Negative control: the comparison sees a one-ULP change of the inputs
    // (gully_point's cell indices and octave stay whole: its wavelength moves).
    std::vector<float> nudged = in;
    for (std::size_t i = 0; i < nudged.size(); ++i) {
        if (mode >= 2 && i % 8 != (mode == 3 ? 1U : 3U)) continue;
        nudged[i] = std::nextafter(nudged[i], 2.0F * nudged[i] + 1.0F);
    }
    EXPECT_GT(differing_words(gpu, cpu_outputs(mode, nudged)), gpu.size() / 4)
        << "a one-ULP input change went unnoticed";

    if (texels != 0 && known_to_differ_on_moltenvk &&
        rhi::query_driver_info(g->device.physical_device()).driver_id == VK_DRIVER_ID_MOLTENVK) {
        GTEST_SKIP() << name << ": " << texels << " of " << k_count
                     << " inputs differ from vista_synth.cpp on MoltenVK (#448)";
    }
    EXPECT_EQ(texels, 0U) << name << " differs from vista_synth.cpp";
}

} // namespace

TEST(GpuVistaProbe, DetailMatchesTheCpuBitForBit) { check_stage(0, "vista_detail"); }

TEST(GpuVistaProbe, GulliesMatchTheCpuBitForBit) { check_stage(1, "vista_gullies"); }

// The gully filter's integer part: cell index -> hash -> jittered point.
TEST(GpuVistaProbe, GullyPointsMatchTheCpuBitForBit) { check_stage(2, "gully_point"); }

// gully_point's vector steps: c + 0.1, then + 0.8 jitter.
TEST(GpuVistaProbe, GullyPointStepsMatchTheCpuBitForBit) { check_stage(3, "gully_point steps"); }

// gully_point's former float2 form, alone in its kernel: the reproduction of
// #448, where MoltenVK lost the point's z lane (off by about its cell index x
// the wavelength) and vista_gullies differed by up to 220 m. Exact elsewhere;
// on MoltenVK, where it still fails, it reports and skips (the only probe that may).
TEST(GpuVistaProbe, FormerVectorGullyPointMatchesTheCpuBitForBit) {
    check_stage(4, "gully_point (former float2 form)", true);
}
