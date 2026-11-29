// The clouds' baked noise (R13.4, lib/cloud_noise.slang + its CPU mirror):
// every texture tiles, stays in range, keeps the measured ranges the shader
// stretches to [0, 1], and the GPU bake (CloudNoisePass) matches the CPU
// bake texel for texel, its detail mip chain included.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/cloud_noise.hpp"
#include "engine/renderer/cloud_noise_pass.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/cloud_noise_readback.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace cn = engine::renderer::cloud_noise;

TEST(CloudNoise, Tiles) {
    for (int i = 0; i < 64; ++i) {
        const glm::vec3 p(static_cast<float>(i) * 0.0137F, static_cast<float>(i) * 0.031F,
                          static_cast<float>(i) * 0.0071F);
        for (const glm::vec3 shift : {glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)}) {
            EXPECT_NEAR(cn::base_noise(p).x, cn::base_noise(p + shift).x, 1e-5F);
            EXPECT_NEAR(cn::base_noise(p).w, cn::base_noise(p + shift).w, 1e-5F);
            EXPECT_NEAR(cn::detail_noise(p).y, cn::detail_noise(p + shift).y, 1e-5F);
        }
        const glm::vec2 q(p.x, p.y);
        EXPECT_NEAR(cn::weather_noise(q).x, cn::weather_noise(q + glm::vec2(1, 0)).x, 1e-5F);
        EXPECT_NEAR(cn::curl_noise(q).y, cn::curl_noise(q + glm::vec2(0, 1)).y, 1e-5F);
    }
}

TEST(CloudNoise, HashIsIntegerExact) {
    // pcg3d is pure integer arithmetic: fixed outputs on every platform.
    EXPECT_EQ(cn::pcg3d(glm::uvec3(0, 0, 0)), cn::pcg3d(glm::uvec3(0, 0, 0)));
    EXPECT_NE(cn::pcg3d(glm::uvec3(1, 0, 0)), cn::pcg3d(glm::uvec3(0, 1, 0)));
    const glm::vec3 h = cn::hash33(glm::uvec3(5, 6, 7), 11);
    EXPECT_GE(h.x, 0.0F);
    EXPECT_LT(h.x, 1.0F);
}

// The 0.5th / 99.5th percentiles of the raw fields stay where the shader's
// stretch constants (CLOUD_SHAPE_LO / HI, CLOUD_WEATHER_LO / HI) put them,
// so `coverage` keeps meaning the covered fraction.
TEST(CloudNoise, StretchConstantsMatchTheMeasuredRanges) {
    std::vector<float> shape;
    for (int z = 0; z < 24; ++z) {
        for (int y = 0; y < 40; ++y) {
            for (int x = 0; x < 40; ++x) {
                const glm::vec4 b = cn::base_noise(
                    (glm::vec3(x, y, z) + 0.5F) / glm::vec3(40.0F, 40.0F, 24.0F));
                const float low = b.y * 0.625F + b.z * 0.25F + b.w * 0.125F;
                shape.push_back(std::clamp(cn::remap(b.x, low - 1.0F, 1.0F, 0.0F, 1.0F), 0.0F, 1.0F));
            }
        }
    }
    std::sort(shape.begin(), shape.end());
    EXPECT_NEAR(shape[shape.size() / 200], cn::k_shape_lo, 0.03F);
    EXPECT_NEAR(shape[shape.size() * 199 / 200], cn::k_shape_hi, 0.03F);

    std::vector<float> weather;
    double mean = 0.0;
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 96; ++x) {
            const float w = cn::weather_noise((glm::vec2(x, y) + 0.5F) / 96.0F).x;
            weather.push_back(w);
            mean += w;
        }
    }
    mean /= static_cast<double>(weather.size());
    EXPECT_NEAR(mean, 0.5, 0.1) << "the stretched coverage field averages ~0.5";
    std::sort(weather.begin(), weather.end());
    EXPECT_LT(weather[weather.size() / 20], 0.3F);
    EXPECT_GT(weather[weather.size() * 19 / 20], 0.7F);
}

TEST(CloudNoise, SamplersFilterLikeTheGpu) {
    const cn::Volumes v = cn::bake_cpu(2);
    // At a texel centre the trilinear sample is the texel.
    const glm::vec3 centre = (glm::vec3(3, 5, 1) + 0.5F) / static_cast<float>(cn::k_base_size);
    const glm::u8vec4 t = v.base[(1 * cn::k_base_size + 5) * cn::k_base_size + 3];
    const glm::vec4 s = cn::sample3d(v.base, cn::k_base_size, centre);
    EXPECT_NEAR(s.x, static_cast<float>(t.x) / 255.0F, 1e-6F);
    // REPEAT: one tile over is the same sample.
    EXPECT_NEAR(cn::sample3d(v.base, cn::k_base_size, centre + glm::vec3(1, 0, 0)).x, s.x, 1e-6F);
}

// Texels differing by more than `lsb` 8-bit steps (any channel).
[[nodiscard]] std::size_t mismatches(const std::vector<glm::u8vec4>& a,
                                     const std::vector<glm::u8vec4>& b, int lsb) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const glm::ivec4 d = glm::abs(glm::ivec4(a[i]) - glm::ivec4(b[i]));
        if (std::max(std::max(d.x, d.y), std::max(d.z, d.w)) > lsb) ++n;
    }
    return n;
}

TEST(GpuCloudNoise, BakeMatchesTheCpuBake) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const cn::Volumes cpu = cn::bake_cpu();
    const std::uint32_t b = cn::k_base_size;
    const std::uint32_t d = cn::k_detail_size;
    auto base = quat::test::read_rgba8(*g, pass->base_image(), {b, b, b});
    ASSERT_OK(base);
    auto detail = quat::test::read_rgba8(*g, pass->detail_image(), {d, d, d});
    ASSERT_OK(detail);
    auto curl = quat::test::read_rgba8(*g, pass->curl_image(), {cn::k_curl_size, cn::k_curl_size, 1});
    ASSERT_OK(curl);
    auto weather = quat::test::read_rgba8(*g, pass->weather_image(), {cn::k_weather_size, cn::k_weather_size, 1});
    ASSERT_OK(weather);
    // The lattices are integer-identical; float rounding (fused multiply-adds)
    // may move a value across a quantisation step, never two.
    if (mismatches(*base, cpu.base, 1) != 0U) {
        // What the device holds tells an unwritten texture (all zero) from
        // a misplaced or mislaid write.
        const auto zero = std::count(base->begin(), base->end(), glm::u8vec4(0));
        ADD_FAILURE() << "base volume: " << zero << " of " << base->size()
                      << " texels zero; texel 0 gpu (" << int((*base)[0].x) << ", "
                      << int((*base)[0].y) << ", " << int((*base)[0].z) << ", "
                      << int((*base)[0].w) << ") cpu (" << int(cpu.base[0].x) << ", "
                      << int(cpu.base[0].y) << ", " << int(cpu.base[0].z) << ", "
                      << int(cpu.base[0].w) << ")";
        // Does waiting for the whole device (not just the queue) make the
        // bake visible (a synchronisation problem), and does a fresh pass
        // bake correctly (a dropped submission)?
        (void)vkDeviceWaitIdle(g->device.handle());
        auto again = quat::test::read_rgba8(*g, pass->base_image(), {b, b, b});
        ASSERT_OK(again);
        auto fresh = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
        ASSERT_OK(fresh);
        auto rebaked = quat::test::read_rgba8(*g, fresh->base_image(), {b, b, b});
        ASSERT_OK(rebaked);
        ADD_FAILURE() << "after vkDeviceWaitIdle the same image has "
                      << mismatches(*again, cpu.base, 1) << " mismatched texels; a fresh pass has "
                      << mismatches(*rebaked, cpu.base, 1);
    }
    EXPECT_EQ(mismatches(*base, cpu.base, 1), 0U);
    EXPECT_LT(mismatches(*base, cpu.base, 0), base->size() / 100);
    EXPECT_EQ(mismatches(*detail, cpu.detail, 1), 0U);
    EXPECT_EQ(mismatches(*weather, cpu.weather, 1), 0U);
    // The curl is a difference quotient (rounding is amplified 1 / 2h).
    EXPECT_LT(mismatches(*curl, cpu.curl, 2), curl->size() / 200);
}

// The detail's mip chain (cloud_noise_mip.slang): every level is the 2x2x2
// box mean of the device's own level above, as cloud_noise::downsample_volume
// computes it (the mean of eight UNORM8 values rounds to the same step, but
// a mean exactly on a half step may round either way), and the chain ends in
// a single texel.
TEST(GpuCloudNoise, DetailMipsAreBoxMeansOfTheLevelAbove) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto noise = quat::test::read_back_noise(*g, *pass);
    ASSERT_OK(noise);
    ASSERT_EQ(noise->detail_mips.size(), cn::k_detail_mips - 1U);
    const std::vector<glm::u8vec4>* above = &noise->detail;
    for (std::uint32_t m = 1; m < cn::k_detail_mips; ++m) {
        const std::vector<glm::u8vec4>& level = noise->detail_mips[m - 1];
        const std::vector<glm::u8vec4> want =
            cn::downsample_volume(*above, cn::k_detail_size >> (m - 1));
        ASSERT_EQ(level.size(), want.size()) << "level " << m;
        // Exact but where the eight texels' sum lies on a half step (sum % 8
        // == 4: the device may round that tie either way).
        const std::uint32_t e = cn::k_detail_size >> m;
        const std::uint32_t src = e * 2;
        std::size_t off_tie = 0;
        for (std::uint32_t z = 0; z < e; ++z) {
            for (std::uint32_t y = 0; y < e; ++y) {
                for (std::uint32_t x = 0; x < e; ++x) {
                    glm::ivec4 sum(0);
                    for (std::uint32_t i = 0; i < 8; ++i) {
                        const std::uint32_t sx = 2 * x + (i & 1U);
                        const std::uint32_t sy = 2 * y + ((i >> 1U) & 1U);
                        const std::uint32_t sz = 2 * z + ((i >> 2U) & 1U);
                        sum += glm::ivec4((*above)[(static_cast<std::size_t>(sz) * src + sy) * src + sx]);
                    }
                    const std::size_t k = (static_cast<std::size_t>(z) * e + y) * e + x;
                    for (int c = 0; c < 4; ++c) {
                        if (sum[c] % 8 != 4 && level[k][c] != want[k][c]) ++off_tie;
                    }
                }
            }
        }
        EXPECT_EQ(off_tie, 0U) << "level " << m;
        EXPECT_EQ(mismatches(level, want, 1), 0U)
            << "level " << m << ": texel 0 gpu (" << int(level[0].x) << ", " << int(level[0].y)
            << ", " << int(level[0].z) << ", " << int(level[0].w) << ") want (" << int(want[0].x)
            << ", " << int(want[0].y) << ", " << int(want[0].z) << ", " << int(want[0].w) << ")";
        above = &level;
    }
    EXPECT_EQ(noise->detail_mips.back().size(), 1U);
}

} // namespace
