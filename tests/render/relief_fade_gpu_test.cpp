// The relief self-shadow's fade against the cascades (#459,
// lib/relief_shadow.slang), run on the GPU through parallax_probe.slang:
//  - The relief depth the GBuffer writes into the albedo's alpha survives
//    the 8-bit round trip on codes 128..254 (covered pixels keep alpha >=
//    0.5) and code 255 means no relief.
//  - Where the cascade cannot resolve the relief's shadow (its length L at
//    most one filter footprint W), and for surfaces without relief, the soft
//    self-shadow is kept bit for bit: lighting is exactly what it was before
//    the fade existed.
//  - Where the cascade resolves it (L >= 4 W), the soft term is dropped, and
//    it fades monotonically between.

#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "render/parallax_probe.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

using quat::test::parallax::run_probe_entry;

struct FadeCase {
    float depth_m, cos_light, texel_world, pcf_radius, shadow;
};

[[nodiscard]] std::vector<glm::vec4> fade_items(const std::vector<FadeCase>& cases) {
    std::vector<glm::vec4> in;
    for (const FadeCase& c : cases) {
        in.emplace_back(c.depth_m, c.cos_light, c.texel_world, c.pcf_radius);
        in.emplace_back(c.shadow, 0.0F, 0.0F, 0.0F);
    }
    return in;
}

// L = D tan(theta) for the light at cos `c`.
[[nodiscard]] float shadow_length(float depth_m, float c) {
    return depth_m * std::sqrt(1.0F - c * c) / c;
}

TEST(GpuReliefFade, DepthCodecKeepsCoverageAndRoundTrips) {
    QUAT_REQUIRE_GPU(g);
    std::vector<glm::vec4> in;
    std::vector<float> depths;
    for (float d = 0.001F; d <= 1.0F; d *= 1.21F) depths.push_back(d);
    for (const float d : depths) in.emplace_back(d, 0.0F, 0.0F, 0.0F);
    in.emplace_back(0.0F, 255.0F / 255.0F, 0.0F, 0.0F);  // no relief both ways
    in.emplace_back(-1.0F, 127.0F / 255.0F, 0.0F, 0.0F); // not a relief code
    in.emplace_back(5.0F, 0.0F, 0.0F, 0.0F);              // clamps to 1 m
    auto out = run_probe_entry(*g, "depth_codec_main", in, in.size(), 1);
    ASSERT_OK(out);
    for (std::size_t i = 0; i < depths.size(); ++i) {
        const float stored = (*out)[i].x; // encode(d) x 255: a code + 0.25
        const float code = std::floor(stored);
        EXPECT_GE(code, 128.0F) << depths[i];
        EXPECT_LE(code, 254.0F) << depths[i];
        EXPECT_NEAR(stored - code, 0.25F, 1e-3F) << depths[i];
    }
    // Decode each stored code: within half a code (~2.8 %) of the depth.
    std::vector<glm::vec4> back;
    for (std::size_t i = 0; i < depths.size(); ++i) {
        back.emplace_back(0.0F, std::floor((*out)[i].x) / 255.0F, 0.0F, 0.0F);
    }
    auto decoded = run_probe_entry(*g, "depth_codec_main", back, back.size(), 1);
    ASSERT_OK(decoded);
    for (std::size_t i = 0; i < depths.size(); ++i) {
        EXPECT_NEAR((*decoded)[i].y / depths[i], 1.0F, 0.03F) << depths[i];
    }
    const std::size_t n = depths.size();
    EXPECT_EQ((*out)[n].x, 255.0F);    // no relief writes 1.0: code 255
    EXPECT_EQ((*out)[n].y, 0.0F);      // and code 255 reads as no relief
    EXPECT_EQ((*out)[n + 1].x, 255.0F);
    EXPECT_EQ((*out)[n + 1].y, 0.0F);  // below 128: not a relief code
    EXPECT_EQ(std::floor((*out)[n + 2].x), 254.0F);
}

// The unresolved band (L <= W) and no relief: weight exactly 1 and the soft
// shadow returned bit for bit, whatever its value.
TEST(GpuReliefFade, UnresolvedReliefKeepsTheSoftShadowBitForBit) {
    QUAT_REQUIRE_GPU(g);
    std::vector<FadeCase> cases;
    const float shadows[] = {0.0F, 0.013F, 0.37F, 0.5F, 0.81F, 0.999F, 1.0F};
    for (const float s : shadows) {
        // A 2 cm relief under a 10 cm cascade texel, sun from 0 to 60 degrees.
        for (const float c : {1.0F, 0.9F, 0.7F, 0.5F}) {
            ASSERT_LE(shadow_length(0.02F, c), 0.1F);
            cases.push_back({0.02F, c, 0.1F, 1.0F, s});
        }
        // Just inside one footprint (W = 0.03 x 3, L = 0.99 W): still whole.
        const float c = 0.6F; // tan = 4/3
        cases.push_back({0.09F * 0.75F * 0.99F, c, 0.03F, 1.0F, s});
        cases.push_back({0.0F, 0.5F, 0.01F, 1.0F, s}); // no relief (code 255)
        cases.push_back({0.05F, 0.5F, 0.0F, 1.0F, s}); // no cascade texel
    }
    auto out = run_probe_entry(*g, "fade_main", fade_items(cases), cases.size(), 1);
    ASSERT_OK(out);
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const FadeCase& c = cases[i];
        EXPECT_EQ((*out)[i].x, 1.0F) << "case " << i;
        EXPECT_EQ(std::bit_cast<std::uint32_t>((*out)[i].y), std::bit_cast<std::uint32_t>(c.shadow))
            << "case " << i << ": the kept soft shadow must be the decoded value, bit for bit";
    }
}

// Resolved (L >= 4 W): the cascade draws the relief's shadow, the soft term
// is dropped (exactly lit); between, the weight falls monotonically.
TEST(GpuReliefFade, ResolvedReliefDropsTheSoftTerm) {
    QUAT_REQUIRE_GPU(g);
    std::vector<FadeCase> cases;
    const float c = 0.5F; // 60 degrees: L = 1.73 D
    for (const float s : {0.0F, 0.3F, 0.9F}) {
        // A 10 cm relief, 4 mm texels, PCF radius 1: W = 12 mm, L = 17 cm.
        ASSERT_GE(shadow_length(0.1F, c), 4.0F * 0.004F * 3.0F);
        cases.push_back({0.1F, c, 0.004F, 1.0F, s});
        // Exactly 4 footprints: the band's far edge.
        cases.push_back({4.0F * 0.006F * 3.0F / std::sqrt(3.0F), c, 0.006F, 1.0F, s});
    }
    // The band: texel shrinking from W = L to W = L / 4.
    const std::size_t band_first = cases.size();
    const float depth = 0.05F;
    const float length = shadow_length(depth, c);
    for (int k = 0; k <= 30; ++k) {
        const float ratio = 1.0F + 3.0F * static_cast<float>(k) / 30.0F; // L / W
        cases.push_back({depth, c, length / ratio / 3.0F, 1.0F, 0.2F});
    }
    auto out = run_probe_entry(*g, "fade_main", fade_items(cases), cases.size(), 1);
    ASSERT_OK(out);
    for (std::size_t i = 0; i < band_first; ++i) {
        EXPECT_NEAR((*out)[i].x, 0.0F, 1e-5F) << "case " << i;
        EXPECT_NEAR((*out)[i].y, 1.0F, 1e-5F) << "case " << i;
    }
    float last = 2.0F;
    for (std::size_t i = band_first; i < cases.size(); ++i) {
        const float w = (*out)[i].x;
        EXPECT_LE(w, last + 1e-6F) << "the weight must fall as the texel shrinks";
        EXPECT_NEAR((*out)[i].y, 1.0F - 0.8F * w, 1e-5F); // lerp(1, 0.2, w)
        last = w;
    }
    EXPECT_NEAR((*out)[band_first].x, 1.0F, 1e-4F);
    EXPECT_NEAR((*out)[cases.size() - 1].x, 0.0F, 1e-4F);
}

} // namespace
