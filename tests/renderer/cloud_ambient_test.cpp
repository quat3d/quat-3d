// The clouds' footprint-filtered detail and their ambient light (R13.4), on
// the CPU twins of lib/clouds.slang (cloud_reference.hpp) and the detail
// mip chain of the CPU bake (cloud_noise.hpp):
//  - the detail's mip level follows the sample's footprint (one level per
//    doubling, level 0 while a texel covers it, the 1-texel mean beyond);
//  - each mip level is the 2x2x2 box mean of the level above, so the chain
//    ends in the volume's mean;
//  - the ambient's octave-weighted diffuse transmittance is 1 at an edge,
//    falls with depth, and keeps more than single scattering would;
//  - the ground under the layer reflects the sky and the shaded sun by its
//    albedo, which follows the weather's snow.

#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/cloud_noise.hpp"
#include "engine/renderer/cloud_reference.hpp"

namespace {

namespace r = engine::renderer;
namespace cn = engine::renderer::cloud_noise;
namespace cr = engine::renderer::cloud_reference;

[[nodiscard]] r::CloudLayerGpu default_layer() {
    return r::make_cloud_layer(r::CloudSettings{}, false, glm::vec3(0.0F), r::CloudLights{});
}

// The detail texel of `l` in km.
[[nodiscard]] float detail_texel_km(const r::CloudLayerGpu& l) {
    return 1.0F / (l.scale.y * static_cast<float>(cn::k_detail_size));
}

} // namespace

TEST(CloudDetail, LodFollowsTheFootprint) {
    const r::CloudLayerGpu l = default_layer();
    const float texel = detail_texel_km(l);
    EXPECT_FLOAT_EQ(cr::detail_lod(l, texel), 0.0F);
    EXPECT_FLOAT_EQ(cr::detail_lod(l, texel * 0.1F), 0.0F); // magnified: level 0
    EXPECT_NEAR(cr::detail_lod(l, texel * 2.0F), 1.0F, 1e-5F);
    EXPECT_NEAR(cr::detail_lod(l, texel * 8.0F), 3.0F, 1e-5F);
    // Beyond the chain: the 1-texel mean.
    EXPECT_FLOAT_EQ(cr::detail_lod(l, texel * 1e4F), static_cast<float>(cn::k_detail_mips - 1));
    EXPECT_FLOAT_EQ(cr::detail_lod(l, 0.0F), 0.0F);
}

TEST(CloudDetail, MipsAreBoxMeansEndingInTheMean) {
    // A 4^3 volume with known texels: each 2x2x2 block of level 0 averages
    // into one texel of level 1.
    std::vector<glm::u8vec4> v(64);
    for (std::uint32_t i = 0; i < v.size(); ++i) {
        v[i] = glm::u8vec4(static_cast<std::uint8_t>(i * 4), 255 - i, (i % 2) * 255, 255);
    }
    const std::vector<glm::u8vec4> m1 = cn::downsample_volume(v, 4);
    ASSERT_EQ(m1.size(), 8U);
    // Texel (0, 0, 0) of level 1 covers x, y, z in {0, 1}: indices
    // 0, 1, 4, 5, 16, 17, 20, 21.
    float red = 0.0F;
    for (const std::uint32_t i : {0U, 1U, 4U, 5U, 16U, 17U, 20U, 21U}) red += v[i].r;
    EXPECT_EQ(m1[0].r, cn::to_unorm8(red / 8.0F / 255.0F));
    EXPECT_EQ(m1[0].b, cn::to_unorm8(0.5F)); // alternating 0 / 255
    EXPECT_EQ(m1[0].a, 255);

    // The CPU bake's chain: one level per halving, the last a single texel
    // within a quantisation step per level of the full volume's mean.
    const cn::Volumes baked = cn::bake_cpu();
    ASSERT_EQ(baked.detail_mips.size(), cn::k_detail_mips - 1U);
    for (std::uint32_t m = 1; m < cn::k_detail_mips; ++m) {
        const std::uint32_t e = cn::k_detail_size >> m;
        EXPECT_EQ(baked.detail_mips[m - 1].size(), static_cast<std::size_t>(e) * e * e);
    }
    glm::dvec4 mean(0.0);
    for (const glm::u8vec4& t : baked.detail) mean += glm::dvec4(t);
    mean /= static_cast<double>(baked.detail.size());
    const glm::u8vec4 last = baked.detail_mips.back()[0];
    for (int c = 0; c < 3; ++c) {
        EXPECT_NEAR(last[c], mean[c], static_cast<double>(cn::k_detail_mips)) << "channel " << c;
    }
    // Sampling between levels blends them, and a footprint past the chain
    // reads the mean everywhere.
    const glm::vec3 uvw(0.31F, 0.77F, 0.12F);
    const glm::vec4 l2 = cn::sample_detail(baked, uvw, 2.0F);
    const glm::vec4 l3 = cn::sample_detail(baked, uvw, 3.0F);
    const glm::vec4 between = cn::sample_detail(baked, uvw, 2.25F);
    for (int c = 0; c < 4; ++c) EXPECT_NEAR(between[c], l2[c] * 0.75F + l3[c] * 0.25F, 1e-5F);
    const glm::vec4 far = cn::sample_detail(baked, uvw, 99.0F);
    EXPECT_NEAR(far.r, static_cast<float>(last.r) / 255.0F, 1e-5F);
}

TEST(CloudAmbient, TransmittanceIsOneAtAnEdgeAndFallsWithDepth) {
    const r::CloudLayerGpu l = default_layer();
    EXPECT_FLOAT_EQ(cr::ambient_transmittance(l, 0.0F), 1.0F);
    float last = 1.0F;
    for (const float tau : {0.1F, 0.5F, 1.0F, 3.0F, 10.0F, 50.0F}) {
        const float t = cr::ambient_transmittance(l, tau);
        EXPECT_LT(t, last) << "tau " << tau;
        EXPECT_GT(t, 0.0F);
        // Multiple scattering keeps more than the diffuse beam alone.
        EXPECT_GT(t, std::exp(-1.66F * tau)) << "tau " << tau;
        last = t;
    }
    // Deep inside a thick base the sky's share is small: the octave with
    // the smallest depth scale (b^2 = 1/4) dominates.
    EXPECT_LT(cr::ambient_transmittance(l, 20.0F), 0.01F);
}

TEST(CloudAmbient, BaseSeesTheGroundAndTopSeesTheSky) {
    const r::CloudLayerGpu l = default_layer();
    const glm::vec3 sky(0.2F, 0.3F, 0.5F);
    const glm::vec3 ground(0.4F, 0.4F, 0.38F);
    // A sample at the top (no cloud above, a thick column below) is lit by
    // the sky alone; one at the base by the ground alone.
    const glm::vec3 top = cr::ambient_scattering(l, sky, ground, 0.0F, 40.0F);
    const glm::vec3 base = cr::ambient_scattering(l, sky, ground, 40.0F, 0.0F);
    for (int c = 0; c < 3; ++c) {
        EXPECT_NEAR(top[c], sky[c] * l.phase.w, 2e-3F);
        EXPECT_NEAR(base[c], ground[c] * l.phase.w, 2e-3F);
    }
    // A thin edge sees both, whole.
    const glm::vec3 edge = cr::ambient_scattering(l, sky, ground, 0.0F, 0.0F);
    for (int c = 0; c < 3; ++c) EXPECT_NEAR(edge[c], (sky[c] + ground[c]) * l.phase.w, 1e-6F);
}

TEST(CloudAmbient, GroundReflectsSkyAndShadedSunByItsAlbedo) {
    r::CloudLights lights;
    lights.ground_albedo = glm::vec3(0.5F);
    const r::CloudLayerGpu l = r::make_cloud_layer(r::CloudSettings{}, false, glm::vec3(0.0F), lights);
    EXPECT_EQ(glm::vec3(l.ground), glm::vec3(0.5F));
    const glm::vec3 sky(0.1F, 0.2F, 0.4F);
    const glm::vec3 e_sun(3.0F);
    // Lambertian: L = albedo (E_sky + E_sun mu T) / pi, with E_sky = pi sky.
    const glm::vec3 lit = cr::ground_radiance(l, sky, 1.0F, e_sun, 0.5F, 1.0F);
    const glm::vec3 shaded = cr::ground_radiance(l, sky, 1.0F, e_sun, 0.5F, 0.0F);
    for (int c = 0; c < 3; ++c) {
        EXPECT_NEAR(shaded[c], 0.5F * sky[c], 1e-6F);
        EXPECT_NEAR(lit[c] - shaded[c], 0.5F * 3.0F * 0.5F / 3.14159265F, 1e-5F);
    }
    // Under a deck the sky's share is what the deck lets through.
    const glm::vec3 under = cr::ground_radiance(l, sky, 0.25F, e_sun, 0.5F, 0.0F);
    for (int c = 0; c < 3; ++c) EXPECT_NEAR(under[c], 0.25F * shaded[c], 1e-6F);
    // A sun below the horizon adds nothing; a black ground reflects nothing.
    EXPECT_EQ(cr::ground_radiance(l, sky, 1.0F, e_sun, -0.2F, 1.0F), shaded);
    r::CloudLights black;
    black.ground_albedo = glm::vec3(0.0F);
    const r::CloudLayerGpu lb = r::make_cloud_layer(r::CloudSettings{}, false, glm::vec3(0.0F), black);
    EXPECT_EQ(cr::ground_radiance(lb, sky, 1.0F, e_sun, 0.5F, 1.0F), glm::vec3(0.0F));
}

TEST(CloudAmbient, GroundAlbedoFollowsTheSnow) {
    EXPECT_EQ(r::cloud_ground_albedo(0.0F), r::k_cloud_ground_albedo);
    for (const float snow : {1.0F, 7.0F}) {
        const glm::vec3 a = r::cloud_ground_albedo(snow);
        for (int c = 0; c < 3; ++c) EXPECT_NEAR(a[c], r::k_cloud_snow_albedo[c], 1e-6F);
    }
    EXPECT_EQ(r::cloud_ground_albedo(std::nanf("")), r::k_cloud_ground_albedo);
    const glm::vec3 half = r::cloud_ground_albedo(0.5F);
    EXPECT_NEAR(half.g, 0.5F * (r::k_cloud_ground_albedo.g + r::k_cloud_snow_albedo.g), 1e-6F);
    // Snow reflects several times what vegetated land does.
    EXPECT_GT(r::k_cloud_snow_albedo.g, 4.0F * r::k_cloud_ground_albedo.g);
}
