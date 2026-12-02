// The clouds' baked noise (R13.4, lib/cloud_noise.slang + its CPU mirror):
// every texture tiles, stays in range, keeps the measured ranges the shader
// stretches to [0, 1], is stored precisely enough not to terrace the density
// (#223), and the GPU bake (CloudNoisePass) matches the CPU
// bake texel for texel, its detail mip chain included.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/cloud_noise.hpp"
#include "engine/renderer/cloud_noise_pass.hpp"
#include "engine/renderer/cloud_reference.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/cloud_noise_readback.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace cn = engine::renderer::cloud_noise;
namespace cr = engine::renderer::cloud_reference;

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
    const cn::Texel t = v.base[(1 * cn::k_base_size + 5) * cn::k_base_size + 3];
    const glm::vec4 s = cn::sample3d(v.base, cn::k_base_size, centre);
    EXPECT_NEAR(s.x, static_cast<float>(t.x) / cn::k_texel_max, 1e-6F);
    // REPEAT: one tile over is the same sample.
    EXPECT_NEAR(cn::sample3d(v.base, cn::k_base_size, centre + glm::vec3(1, 0, 0)).x, s.x, 1e-6F);
}

// Texels differing by more than `lsb` UNORM16 steps (any channel).
[[nodiscard]] std::size_t mismatches(const std::vector<cn::Texel>& a,
                                     const std::vector<cn::Texel>& b, int lsb) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const glm::ivec4 d = glm::abs(glm::ivec4(a[i]) - glm::ivec4(b[i]));
        if (std::max(std::max(d.x, d.y), std::max(d.z, d.w)) > lsb) ++n;
    }
    return n;
}

// How far (in UNORM16 steps) the device's base-noise value may sit from the
// CPU's, derived from Vulkan's precision table ("Precision and Operation of
// SPIR-V Instructions"), not from a measurement. The bake is loaded without
// contraction, so + - * round correctly and repeat the CPU's operations; the
// lattice hashes are integers. What remains inexact are the divisions
// (2.5 ULP) and sqrt (inherited from 1 / inversesqrt: 2 + 2.5 ULP, so 5 ULP
// is a safe bound). On the red channel (the longest path):
//   - worley_fbm: three Worley octaves, each 1 - sqrt(best), weighted
//     0.625 / 0.25 / 0.125: at most 5 ULP of a value < 1, so <= 5 * 2^-24;
//   - perlin_fbm's sum / norm: 2.5 ULP, then * 0.5: <= 1.25 * 2^-24;
//   - remap(perlin, worley - 1, 1, 0, 1) = (p - w + 1) / (2 - w), whose
//     sensitivities to p and w are 1 / (2 - w) and (p - 1) / (2 - w)^2,
//     both <= 1 for p, w in [0, 1]; its own division 2.5 ULP of a
//     result < 2: <= 5 * 2^-24;
//   - the correctly rounded operations after a differing input add at most
//     half an ULP each, about a dozen on the path: <= 6 * 2^-24.
// Total <= 17.25 * 2^-24; doubled for margin, 2^-19 = 0.125 steps of 65535.
// The other channels (Worley fBm only) stay well inside it. Since both
// sides round x * 65535 + 0.5 down identically (unorm16_bits, to_unorm16),
// a texel can differ only where the CPU's unquantised value lies within this
// distance of a half step.
constexpr double k_bake_error_steps = 65535.0 / 524288.0; // 2^-19 in steps

TEST(GpuCloudNoise, BakeMatchesTheCpuBake) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const cn::Volumes cpu = cn::bake_cpu();
    const std::uint32_t b = cn::k_base_size;
    const std::uint32_t d = cn::k_detail_size;
    auto base = quat::test::read_noise_texels(*g, pass->base_image(), {b, b, b});
    ASSERT_OK(base);
    auto detail = quat::test::read_noise_texels(*g, pass->detail_image(), {d, d, d});
    ASSERT_OK(detail);
    auto curl = quat::test::read_noise_texels(*g, pass->curl_image(), {cn::k_curl_size, cn::k_curl_size, 1});
    ASSERT_OK(curl);
    auto weather = quat::test::read_noise_texels(*g, pass->weather_image(), {cn::k_weather_size, cn::k_weather_size, 1});
    ASSERT_OK(weather);
    // The lattices are integer-identical; float rounding (the device's
    // division and sqrt, k_bake_error_steps) may move a value across a
    // quantisation step, never two.
    if (mismatches(*base, cpu.base, 1) != 0U) {
        // What the device holds tells an unwritten texture (all zero) from
        // a misplaced or mislaid write.
        const auto zero = std::count(base->begin(), base->end(), cn::Texel(0));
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
        auto again = quat::test::read_noise_texels(*g, pass->base_image(), {b, b, b});
        ASSERT_OK(again);
        auto fresh = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
        ASSERT_OK(fresh);
        auto rebaked = quat::test::read_noise_texels(*g, fresh->base_image(), {b, b, b});
        ASSERT_OK(rebaked);
        ADD_FAILURE() << "after vkDeviceWaitIdle the same image has "
                      << mismatches(*again, cpu.base, 1) << " mismatched texels; a fresh pass has "
                      << mismatches(*rebaked, cpu.base, 1);
    }
    EXPECT_EQ(mismatches(*base, cpu.base, 1), 0U);
    // #391: on the NVIDIA L4 about 12 % of the base texels differ by a step
    // (lavapipe: none), within what the precision table allows. Each
    // differing channel must sit within k_bake_error_steps of a half step;
    // one farther away is a real disagreement, not rounding.
    std::size_t differing = 0;
    std::size_t far = 0;
    double worst = 0.0;
    for (std::size_t i = 0; i < base->size(); ++i) {
        if ((*base)[i] == cpu.base[i]) continue;
        ++differing;
        const glm::uvec3 t(i % b, (i / b) % b, i / (static_cast<std::size_t>(b) * b));
        const glm::vec4 v = cn::base_noise((glm::vec3(t) + 0.5F) / static_cast<float>(b));
        for (int c = 0; c < 4; ++c) {
            if ((*base)[i][c] == cpu.base[i][c]) continue;
            const double x = static_cast<double>(std::clamp(v[c], 0.0F, 1.0F)) * 65535.0;
            const double from_half = std::abs(x - std::floor(x) - 0.5);
            worst = std::max(worst, from_half);
            if (from_half > k_bake_error_steps) ++far;
        }
    }
    std::printf("[cloud noise] base: %zu of %zu texels differ by one step; the farthest from "
                "a half step by %.4f steps (bound %.4f)\n",
                differing, base->size(), worst, k_bake_error_steps);
    EXPECT_EQ(far, 0U) << "channels that differ although the CPU value is farther than "
                       << k_bake_error_steps << " steps from a half step (worst " << worst
                       << ")";
    EXPECT_EQ(mismatches(*detail, cpu.detail, 1), 0U);
    EXPECT_EQ(mismatches(*weather, cpu.weather, 1), 0U);
    // The curl is a difference quotient (rounding is amplified 1 / 2h).
    EXPECT_LT(mismatches(*curl, cpu.curl, 2), curl->size() / 200);
}

// The detail's mip chain (cloud_noise_mip.slang): every level is the 2x2x2
// #391: the bakes are the CPU mirror's twins, so they are loaded without
// floating-point contraction: a driver that fuses the interpolation's
// multiplies into adds (the NVIDIA L4 does; lavapipe does not) moved 11.5 %
// of the base texels by one step. The cache refuses a second load with other
// options, so these loads succeed only if the pass loaded the bakes strict.
TEST(GpuCloudNoise, BakesLoadWithoutContraction) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    for (const char* bake : {"/cloud_noise_bake.spv", "/cloud_noise_bake_2d.spv"}) {
        auto module = g->cache.load(g->shader_dir + bake, {.strict_float = true});
        ASSERT_OK(module) << bake;
        EXPECT_TRUE((*module)->strict_float) << bake;
    }
}

// box mean of the device's own level above, as cloud_noise::downsample_volume
// computes it (the mean of eight UNORM16 values rounds to the same step, but
// a mean exactly on a half step may round either way), and the chain ends in
// a single texel.
TEST(GpuCloudNoise, DetailMipsAreBoxMeansOfTheLevelAbove) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto noise = quat::test::read_back_noise(*g, *pass);
    ASSERT_OK(noise);
    ASSERT_EQ(noise->detail_mips.size(), cn::k_detail_mips - 1U);
    const std::vector<cn::Texel>* above = &noise->detail;
    for (std::uint32_t m = 1; m < cn::k_detail_mips; ++m) {
        const std::vector<cn::Texel>& level = noise->detail_mips[m - 1];
        const std::vector<cn::Texel> want =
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

namespace {

// The baked textures quantised once more to `bits` per channel.
[[nodiscard]] cn::Volumes requantised(const cn::Volumes& v, int bits) {
    const float levels = static_cast<float>((1 << bits) - 1);
    const auto q = [levels](std::vector<cn::Texel>& texels) {
        for (cn::Texel& t : texels) {
            const glm::vec4 x = glm::round(glm::vec4(t) / cn::k_texel_max * levels) / levels;
            t = cn::Texel(glm::round(x * cn::k_texel_max));
        }
    };
    cn::Volumes out = v;
    q(out.base);
    q(out.detail);
    for (std::vector<cn::Texel>& level : out.detail_mips) q(level);
    q(out.curl);
    q(out.weather);
    return out;
}

// The largest density change quantising the noise to `bits` makes, over a
// lattice of points through a fair-weather layer.
[[nodiscard]] float quantisation_error(const r::CloudLayerGpu& l, const cn::Volumes& v, int bits) {
    const cn::Volumes coarse = requantised(v, bits);
    float worst = 0.0F;
    for (int i = 0; i < 24; ++i) {
        for (int j = 0; j < 24; ++j) {
            for (int k = 1; k < 10; ++k) {
                const glm::vec3 p(-18.0F + 1.53F * static_cast<float>(i),
                                  l.shell.x + l.shell.y * 0.1F * static_cast<float>(k),
                                  -18.0F + 1.49F * static_cast<float>(j));
                worst = std::max(worst, std::abs(cr::density(l, coarse, p, false) -
                                                 cr::density(l, v, p, false)));
            }
        }
    }
    return worst;
}

} // namespace

// #223: the density remaps a 0.23-wide band of the base shape to 0..1 and
// renormalises by the coverage, a gain of ~10 at fair-weather coverage. With
// UNORM8 noise one stored step moved the density by ~2 % of its range; the
// quantised field's terraces, seen edge-on through kilometres of cloud,
// printed vertical streaks on every low, grazing view (the `physics` row).
// The noise is RGBA16 UNORM now. Quantisation error is linear in the step,
// so the shipped format's error is the 10-bit error / 64.
TEST(CloudNoise, StoredPrecisionKeepsTheDensitySmooth) {
    const cn::Volumes v = cn::bake_cpu();
    const r::CloudLayerGpu l = r::make_cloud_layer(r::CloudSettings{}, false, glm::vec3(0.0F),
                                                   r::CloudLights{});
    const float e8 = quantisation_error(l, v, 8);
    const float e10 = quantisation_error(l, v, 10);
    std::printf("[cloud noise] density error from quantising the noise: 8 bits %.4f, "
                "10 bits %.4f, 16 bits ~%.6f\n",
                static_cast<double>(e8), static_cast<double>(e10),
                static_cast<double>(e10 / 64.0F));
    EXPECT_GT(e8, 0.01F) << "8-bit noise is expected to terrace the density (the #223 cause)";
    EXPECT_LT(e10, e8 * 0.5F) << "the error does not scale with the quantisation step";
    EXPECT_LT(e10 / 64.0F, 0.001F) << "the stored noise terraces the density";
}
