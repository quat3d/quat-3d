// The clouds' footprint-filtered detail and their ambient light (R13.4), on
// the CPU twins of lib/clouds.slang (cloud_reference.hpp) and the detail
// mip chain of the CPU bake (cloud_noise.hpp):
//  - the detail's mip level follows the sample's footprint (one level per
//    doubling, level 0 while a texel covers it, the 1-texel mean beyond);
//  - each mip level is the 2x2x2 box mean of the level above, so the chain
//    ends in the volume's mean;
//  - the ambient's two-stream diffuse transmittance is 1 at an edge,
//    falls with depth, and keeps more than single scattering would; the
//    scattered ambient is the sphere mean of the sky (upper hemisphere) and
//    ground (lower) light reaching the sample;
//  - the ground under the layer reflects the sky and the shaded sun by its
//    albedo, which follows the weather's snow.

#include <cmath>
#include <cstdint>
#include <utility>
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
    std::vector<cn::Texel> v(64);
    for (std::uint32_t i = 0; i < v.size(); ++i) {
        v[i] = cn::Texel(i * 1000U, 65535U - i, (i % 2U) * 65535U, 65535U);
    }
    const std::vector<cn::Texel> m1 = cn::downsample_volume(v, 4);
    ASSERT_EQ(m1.size(), 8U);
    // Texel (0, 0, 0) of level 1 covers x, y, z in {0, 1}: indices
    // 0, 1, 4, 5, 16, 17, 20, 21.
    float red = 0.0F;
    for (const std::uint32_t i : {0U, 1U, 4U, 5U, 16U, 17U, 20U, 21U}) red += v[i].r;
    EXPECT_EQ(m1[0].r, cn::to_unorm16(red / 8.0F / cn::k_texel_max));
    EXPECT_EQ(m1[0].b, cn::to_unorm16(0.5F)); // alternating 0 / 65535
    EXPECT_EQ(m1[0].a, 65535);

    // The CPU bake's chain: one level per halving, the last a single texel
    // within a quantisation step per level of the full volume's mean.
    const cn::Volumes baked = cn::bake_cpu();
    ASSERT_EQ(baked.detail_mips.size(), cn::k_detail_mips - 1U);
    for (std::uint32_t m = 1; m < cn::k_detail_mips; ++m) {
        const std::uint32_t e = cn::k_detail_size >> m;
        EXPECT_EQ(baked.detail_mips[m - 1].size(), static_cast<std::size_t>(e) * e * e);
    }
    glm::dvec4 mean(0.0);
    for (const cn::Texel& t : baked.detail) mean += glm::dvec4(t);
    mean /= static_cast<double>(baked.detail.size());
    const cn::Texel last = baked.detail_mips.back()[0];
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
    EXPECT_NEAR(far.r, static_cast<float>(last.r) / cn::k_texel_max, 1e-5F);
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
        // The two-stream transmittance of the column (#341).
        EXPECT_FLOAT_EQ(t, cr::two_stream_transmittance(tau)) << "tau " << tau;
        last = t;
    }
    // Deep inside a thick base the sky's share is small but not nil: it
    // falls as 1 / tau (a thick deck's base is grey, not black).
    EXPECT_LT(cr::ambient_transmittance(l, 200.0F), 0.1F);
    EXPECT_GT(cr::ambient_transmittance(l, 200.0F), 0.03F);
}

namespace {

// The radiance an isotropic scatterer sends out under incident radiance
// `sky_in` from every upward direction and `ground_in` from every downward
// one: (1 / 4 pi) times the integral of the incident radiance over the
// sphere, by a midpoint rule in (cos theta, phi) — derived here
// independently of cloud_ambient's closed form.
[[nodiscard]] glm::dvec3 isotropic_inscatter(const glm::dvec3& sky_in, const glm::dvec3& ground_in) {
    constexpr int n_mu = 400;
    constexpr int n_phi = 64;
    constexpr double pi = 3.14159265358979323846;
    glm::dvec3 sum(0.0);
    for (int i = 0; i < n_mu; ++i) {
        const double mu = -1.0 + (i + 0.5) * 2.0 / n_mu; // dω = dmu dphi
        for (int j = 0; j < n_phi; ++j) sum += mu > 0.0 ? sky_in : ground_in;
    }
    const double d_omega = (2.0 / n_mu) * (2.0 * pi / n_phi);
    return sum * d_omega / (4.0 * pi);
}

} // namespace

TEST(CloudAmbient, ScatteredAmbientIsTheSphereMeanOfSkyAndGround) {
    const r::CloudLayerGpu l = default_layer();
    const glm::vec3 sky(0.2F, 0.3F, 0.5F);
    const glm::vec3 ground(0.4F, 0.4F, 0.38F);
    for (const auto& [tau_up, tau_down] : {std::pair{0.0F, 0.0F}, std::pair{0.0F, 40.0F},
                                           std::pair{40.0F, 0.0F}, std::pair{2.0F, 0.5F}}) {
        // The light arriving from each hemisphere after crossing the cloud.
        const glm::dvec3 sky_in = glm::dvec3(sky) * double(cr::ambient_transmittance(l, tau_up));
        const glm::dvec3 ground_in =
            glm::dvec3(ground) * double(cr::ambient_transmittance(l, tau_down));
        const glm::dvec3 want = isotropic_inscatter(sky_in, ground_in) * double(l.phase.w);
        const glm::vec3 got = cr::ambient_scattering(l, sky, ground, tau_up, tau_down);
        for (int c = 0; c < 3; ++c) {
            EXPECT_NEAR(got[c], want[c], 1e-5) << "tau " << tau_up << " / " << tau_down;
        }
    }
    // A thin edge under an open sky over black ground scatters half the sky's
    // radiance: the sky fills only half of the directions.
    const glm::vec3 half = cr::ambient_scattering(l, sky, glm::vec3(0.0F), 0.0F, 0.0F);
    for (int c = 0; c < 3; ++c) EXPECT_NEAR(half[c], 0.5F * sky[c] * l.phase.w, 1e-6F);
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
