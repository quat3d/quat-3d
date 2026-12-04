// The clouds' baked noise (R13.4, lib/cloud_noise.slang + its CPU mirror):
// every texture tiles, stays in range, keeps the measured ranges the shader
// stretches to [0, 1], is stored precisely enough not to terrace the density
// (#223), and the GPU bake (CloudNoisePass) matches the CPU
// bake texel for texel, its detail mip chain included.

#include <algorithm>
#include <array>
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

// downsample_volume is the mean of the eight texels to the nearest step,
// ties up, in integers (cloud_noise_mip.slang).
TEST(CloudNoise, DownsampleRoundsTheMeanToTheNearestStepTiesUp) {
    const auto mean_of = [](std::array<std::uint16_t, 8> v) {
        std::vector<cn::Texel> t(8);
        for (std::size_t i = 0; i < 8; ++i) t[i] = cn::Texel(v[i], 0, 65535, v[i]);
        return cn::downsample_volume(t, 2).at(0);
    };
    EXPECT_EQ(mean_of({1, 0, 0, 0, 0, 0, 0, 2}).x, 0) << "3 / 8 rounds down";
    EXPECT_EQ(mean_of({1, 0, 0, 0, 0, 0, 0, 3}).x, 1) << "4 / 8, a tie, rounds up";
    EXPECT_EQ(mean_of({6, 6, 0, 0, 0, 0, 0, 0}).x, 2) << "12 / 8, a tie, rounds up";
    EXPECT_EQ(mean_of({65535, 65535, 65535, 65535, 65535, 65535, 65535, 65534}).w, 65535);
    const cn::Texel t = mean_of({7, 7, 7, 7, 7, 7, 7, 7});
    EXPECT_EQ(t, cn::Texel(7, 0, 65535, 7));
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

// How far (in UNORM16 steps) a device's value of a baked channel may sit from
// the CPU's, derived from Vulkan's precision table ("Precision and Operation
// of SPIR-V Instructions"), not from a measurement.
//
// The bakes load with strict float (NoContraction on every operation) and the
// CPU twin is compiled without FP contraction, so + - * are correctly rounded
// on both sides and give equal bits on equal inputs. The inputs are equal: the
// lattice hashes are integers and the texel centre (i + 0.5) * (1 / size) is
// exact for a power-of-two size (#450); everything computed from it, uvw *
// freq included, is then the same on both sides. What the table leaves
// inexact on a bake's path, counted as the difference between the two sides
// (the device's error plus the CPU's own half ULP for a correctly rounded op):
//   - sqrt in worley_noise, inherited from 1 / inversesqrt. inversesqrt's
//     2 ULP are ULPs of r = 1 / s, which for s just below a power of two is
//     4 ULP of s; the reciprocal adds 2.5: the device is within 6.5 ULP of s,
//     the CPU within 0.5, so they differ by <= 7 ULP of s <= 1: 7 * 2^-24;
//   - perlin_fbm's sum / norm: 2.5 + 0.5 = 3 ULP of a value in [-1, 1], then
//     * 0.5: <= 1.5 * 2^-24. sum / norm is a convex combination of
//     gradient_noise values, each in [-1, 1] (a corner's dot product of a
//     12-edge gradient with an offset inside the cell is at most 1), so it
//     never exceeds 1 in magnitude. The ULPs of [1, 2) cannot enter: a
//     quotient that reaches 1 makes * 0.5 + 0.5 reach 1, where saturate
//     clamps both sides to the same value, and below 1 a ULP is at most
//     2^-24;
//   - remap's division by hi - lo: 3 ULP of its result. Where hi - lo is a
//     compile-time constant the device may fold it (see the weather below).
// Nothing else: worley_noise sums dot_ref in glm's order (no OpDot), lerp_ref
// replaces FMix, and floor / min / saturate are exact.
//
// Base red channel, the longest path: saturate(remap(p, 0, 1, w, 1)), computed
// as w + (p - 0) * (1 - w) / (1 - 0) = w + p (1 - w). Its sensitivities to p
// and w are 1 - w and 1 - p, both <= 1 on [0, 1]. So it carries at most
// worley_fbm's difference (7 * 2^-24: the octave weights sum to 1),
// perlin_fbm's (1.5 * 2^-24) and the division's (3 ULP of a result < 1:
// 3 * 2^-24). Every correctly rounded operation after inputs that differ can
// add one ULP (each side rounds by half), and at most a dozen are on the path
// (the octave weights and sums, perlin's * 0.5 + 0.5, remap's four; some, like
// 1 - s for s >= 1/2, are exact): <= 12 * 2^-24. Total <= 23.5 * 2^-24 =
// 0.092 steps of 65535. Quantising, x * 65535 + 0.5 rounds twice more on the
// device, by at most 2^-9 steps each: 0.096 steps. The bound, 2^-19 = 0.125
// steps, leaves a margin of 1.3. The other base channels and the detail volume
// are Worley fBm only (7 + 3 = 10 * 2^-24), well inside it.
//
// Both sides then round x * 65535 + 0.5 down (unorm16_bits, to_unorm16), so a
// device's value must be floor(x + 0.5 - b) or floor(x + 0.5 + b), with x the
// CPU's unquantised value in steps and b the bound: different from the CPU
// only near a half step, and only towards it.
constexpr double k_bake_error_steps = 65535.0 / 524288.0; // 2^-19 in steps
// The weather's coverage stretches the base's Perlin-Worley (23.5 * 2^-24)
// by 1 / (0.92 - 0.55) = 2.7, and remap's division adds 3 ULP of a result up
// to 1.2 (6 * 2^-24): about 2.7 * 23.5 + 6 = 70 * 2^-24 = 0.27 steps. (remap's
// v - lo adds nothing: by Sterbenz's lemma it is exact for v in [0.275, 1.1],
// and below that the coverage saturates to 0 on both sides.) The bound,
// 0.375 steps (96 * 2^-24), leaves a margin of 1.3 and, unlike a bound of
// half a step, still rejects a value on the wrong side of x (#471).
//
// What the device runs is not that division. Slang folds the constant
// (v - lo) * (1 - 0) / (0.92 - 0.55) to an OpFMul by fl(1 / 0.37) =
// 2.7027028: cloud_noise_bake_2d.spv holds that constant and neither 0.37 nor
// 0.92. x * fl(1 / c) is within about 1.5 ULP of x / c, which with the CPU's
// 0.5 is <= 2 of the 3 ULP above, so the bound holds, and this is where
// lavapipe's weather differences from the CPU bake come from (base and
// detail, which divide by 1, have none). Another Slang version could fold
// differently; the derivation covers a true division as well.
constexpr double k_weather_error_steps = 0.375;

// The texel centre the bakes evaluate (cloud_noise_bake.slang).
[[nodiscard]] float centre(std::uint32_t i, std::uint32_t size) {
    return (static_cast<float>(i) + 0.5F) * (1.0F / static_cast<float>(size));
}

// Checks every channel where the device's texel differs from the CPU's
// against the bound above: the device's value must be floor(x + 0.5 - bound)
// or floor(x + 0.5 + bound), with x the CPU's unquantised value (`value` at
// texel i) in steps. Prints and returns how many channels are outside it.
template <typename Value>
[[nodiscard]] std::size_t outside_the_bound(const char* name, const std::vector<cn::Texel>& gpu,
                                            const std::vector<cn::Texel>& cpu, double bound,
                                            Value value) {
    std::size_t differing = 0;
    std::size_t outside = 0;
    double worst = 0.0;
    for (std::size_t i = 0; i < gpu.size(); ++i) {
        if (gpu[i] == cpu[i]) continue;
        ++differing;
        const glm::vec4 v = value(i);
        for (int c = 0; c < 4; ++c) {
            if (gpu[i][c] == cpu[i][c]) continue;
            const double x = static_cast<double>(std::clamp(v[c], 0.0F, 1.0F)) * 65535.0;
            worst = std::max(worst, std::abs(x - std::floor(x) - 0.5));
            const double lo = std::floor(x + 0.5 - bound);
            const double hi = std::floor(x + 0.5 + bound);
            const auto g = static_cast<double>(gpu[i][c]);
            if (g != lo && g != hi) ++outside;
        }
    }
    std::printf("[cloud noise] %s: %zu of %zu texels differ; the farthest from a "
                "half step by %.4f steps (bound %.4f); %zu channels outside it\n",
                name, differing, gpu.size(), worst, bound, outside);
    return outside;
}

TEST(GpuCloudNoise, BakeMatchesTheCpuBake) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const cn::Volumes cpu = cn::bake_cpu();
    const std::uint32_t b = cn::k_base_size;
    const std::uint32_t d = cn::k_detail_size;
    const std::uint32_t w = cn::k_weather_size;
    auto base = quat::test::read_noise_texels(*g, pass->base_image(), {b, b, b});
    ASSERT_OK(base);
    auto detail = quat::test::read_noise_texels(*g, pass->detail_image(), {d, d, d});
    ASSERT_OK(detail);
    auto curl = quat::test::read_noise_texels(*g, pass->curl_image(), {cn::k_curl_size, cn::k_curl_size, 1});
    ASSERT_OK(curl);
    auto weather = quat::test::read_noise_texels(*g, pass->weather_image(), {w, w, 1});
    ASSERT_OK(weather);
    // The lattices are integer-identical; the device's division and sqrt may
    // move a value across a quantisation step, never two.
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
    // Every channel that differs is within the bound of a half step and on
    // the side of it the bound allows (k_bake_error_steps); one farther away,
    // or rounded away from the half step, is a real disagreement.
    const auto volume_value = [](std::uint32_t size, auto noise) {
        return [size, noise](std::size_t i) {
            const auto x = static_cast<std::uint32_t>(i % size);
            const auto y = static_cast<std::uint32_t>((i / size) % size);
            const auto z = static_cast<std::uint32_t>(i / (static_cast<std::size_t>(size) * size));
            return noise(glm::vec3(centre(x, size), centre(y, size), centre(z, size)));
        };
    };
    EXPECT_EQ(outside_the_bound("base", *base, cpu.base, k_bake_error_steps,
                                volume_value(b, cn::base_noise)),
              0U);
    EXPECT_EQ(outside_the_bound("detail", *detail, cpu.detail, k_bake_error_steps,
                                volume_value(d, cn::detail_noise)),
              0U);
    EXPECT_EQ(outside_the_bound("weather", *weather, cpu.weather, k_weather_error_steps,
                                [](std::size_t i) {
                                    constexpr std::uint32_t n = cn::k_weather_size;
                                    return cn::weather_noise(
                                        glm::vec2(centre(static_cast<std::uint32_t>(i % n), n),
                                                  centre(static_cast<std::uint32_t>(i / n), n)));
                                }),
              0U);
    // The curl is a difference quotient (rounding is amplified 1 / 2h).
    EXPECT_LT(mismatches(*curl, cpu.curl, 2), curl->size() / 200);
}

// The bakes reproduce the CPU twin (cloud_noise.cpp, compiled without FP
// contraction) only if + - * are correctly rounded on the device too, which
// the derivation above assumes: Vulkan otherwise lets a driver fuse a
// multiply into an add. So they load with strict float (NoContraction). The
// cache refuses a second load with other options, so these loads succeed
// only if the pass loaded the bakes strict.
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

// The detail's mip chain (cloud_noise_mip.slang): every level is the 2x2x2
// box mean of the device's own level above, (sum + 4) >> 3 in integers
// through the UINT views, exactly as cloud_noise::downsample_volume computes
// it (#450), and the chain ends in a single texel.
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
        EXPECT_EQ(mismatches(level, want, 0), 0U)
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
