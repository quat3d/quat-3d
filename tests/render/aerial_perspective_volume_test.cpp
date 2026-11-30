// The aerial perspective volume (R13.3; Hillaire 2020 sec. 5.3) against a CPU
// mirror (support/aerial_reference.hpp):
//  - every slice's transmittance (alpha) is the product of the medium's
//    per-step transmittances, which checks the slice mapping (ap_depth_km vs
//    the distances the march writes) without any LUT;
//  - every slice's in-scattering (rgb) matches the mirror's march, which
//    samples the device's own transmittance and multiple-scattering LUTs;
//  - the composite applies the volume to an opaque wall as col * T + S at
//    the wall's distance.

#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/aerial_perspective_pass.hpp"
#include "engine/renderer/atmosphere_pass.hpp"
#include "support/aerial_reference.hpp"
#include "support/expect_ok.hpp"
#include "support/fog_scene.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"
#include "support/volume_readback.hpp"
#include "support/volumetrics_harness.hpp"

namespace {

namespace r = engine::renderer;
namespace ap = quat::test::aerial;
using quat::test::VolumetricsHarness;
using quat::test::VolumetricsScene;

static_assert(ap::k_size == r::aerial_perspective_size);
static_assert(ap::k_slices == r::aerial_perspective_slices);

// A level view north over clear air (no clouds, no fog), the sun high in
// the south-east, and an opaque wall 4 km away.
[[nodiscard]] VolumetricsScene clear_air_scene() {
    VolumetricsScene s;
    s.atmosphere = true;
    s.fog = false;
    s.clouds.coverage = 0.0F;
    s.clouds.cirrus_coverage = 0.0F;
    s.camera = {0.0F, 2.0F, 0.0F};
    s.target = {0.0F, 2.0F, -10.0F};
    s.sun_to = glm::normalize(glm::vec3(0.3F, 0.8F, 0.5F));
    s.scene_depth = quat::test::depth_at(4000.0F);
    s.background = glm::vec4(0.2F, 0.5F, 1.0F, 1.0F);
    return s;
}

struct Readback {
    std::vector<glm::vec4> volume;
    ap::Lut                transmittance;
    ap::Lut                multiscatter;
    quat::test::HostImage  composite;
};

[[nodiscard]] std::expected<Readback, engine::core::Error>
render_and_read(quat::test::GpuContext& g, const VolumetricsScene& s) {
    auto h = VolumetricsHarness::create(g);
    if (!h) return std::unexpected(h.error());
    auto out = (*h)->render(s, 0, 0.0F);
    if (!out) return std::unexpected(out.error());
    Readback rb;
    rb.composite = std::move(out->composite);
    auto vol = quat::test::read_rgba16f_volume(g, (*h)->aerial_perspective_image(),
                                               {ap::k_size, ap::k_size, ap::k_slices});
    if (!vol) return std::unexpected(vol.error());
    rb.volume = std::move(*vol);
    const r::AtmospherePass& atmos = (*h)->atmosphere();
    constexpr VkExtent2D te = r::AtmospherePass::transmittance_extent;
    constexpr VkExtent2D me = r::AtmospherePass::multiscatter_extent;
    auto t = quat::test::read_rgba16f(g, atmos.transmittance_image(), 0, 0, te.width, te.height);
    if (!t) return std::unexpected(t.error());
    rb.transmittance = {std::move(*t), te.width, te.height};
    auto m = quat::test::read_rgba16f(g, atmos.multiscatter_image(), 0, 0, me.width, me.height);
    if (!m) return std::unexpected(m.error());
    rb.multiscatter = {std::move(*m), me.width, me.height};
    return rb;
}

// The view direction of volume texel (x, y), as view_ray in atmos_aerial.
[[nodiscard]] glm::dvec3 texel_ray(const VolumetricsScene& s, std::uint32_t x, std::uint32_t y) {
    const glm::dmat4 inv = glm::inverse(glm::dmat4(quat::test::scene_view_proj(s)));
    const glm::dvec2 ndc = (glm::dvec2(x, y) + 0.5) / static_cast<double>(ap::k_size) * 2.0 - 1.0;
    const glm::dvec4 a = inv * glm::dvec4(ndc, 1.0, 1.0);
    const glm::dvec4 b = inv * glm::dvec4(ndc, 0.5, 1.0);
    return glm::normalize(glm::dvec3(a) / a.w - glm::dvec3(b) / b.w);
}

// Texels across the volume: centre, corners of the view, above and below
// the horizon.
constexpr std::uint32_t k_texels[][2] = {{16, 16}, {3, 3}, {28, 4}, {4, 28}, {29, 29}, {16, 8}};

[[nodiscard]] glm::vec4 volume_texel(const Readback& rb, std::uint32_t x, std::uint32_t y,
                                     std::uint32_t k) {
    return rb.volume[(static_cast<std::size_t>(k) * ap::k_size + y) * ap::k_size + x];
}

} // namespace

// Alpha is the mean transmittance from the camera to each slice centre. The
// device stores it as fp16, so it is within half an ulp of [0.5, 1]'s
// spacing (2^-11 ~ 4.9e-4) of the float32 march, which is within ~1e-6 of
// this double one: 1e-3 bounds both.
TEST(GpuAerialPerspective, SliceTransmittanceMatchesTheMedium) {
    QUAT_REQUIRE_GPU(g);
    const VolumetricsScene s = clear_air_scene();
    auto rb = render_and_read(*g, s);
    ASSERT_OK(rb);
    for (const auto& t : k_texels) {
        const auto ref = ap::march(rb->transmittance, rb->multiscatter, texel_ray(s, t[0], t[1]),
                                   glm::dvec3(s.sun_to), 1.0);
        for (std::uint32_t k = 0; k < ap::k_slices; ++k) {
            EXPECT_NEAR(volume_texel(*rb, t[0], t[1], k).a, ref[k].a, 1e-3)
                << "texel (" << t[0] << ", " << t[1] << ") slice " << k;
        }
    }
    // The far slices see tens of kilometres of air: the volume is not trivially 1.
    EXPECT_LT(volume_texel(*rb, 16, 16, ap::k_slices - 1).a, 0.6F);
}

// rgb is the in-scattering from the camera to each slice centre, with the
// same LUT texels on both sides. The remaining differences are the fp16
// storage (relative 2^-11) and float32 against double accumulation
// (~1e-6 relative), so 2e-3 relative plus 1e-6 absolute (for the near,
// nearly empty slices) bounds them.
TEST(GpuAerialPerspective, SliceInScatteringMatchesTheReference) {
    QUAT_REQUIRE_GPU(g);
    const VolumetricsScene s = clear_air_scene();
    auto rb = render_and_read(*g, s);
    ASSERT_OK(rb);
    for (const auto& t : k_texels) {
        const auto ref = ap::march(rb->transmittance, rb->multiscatter, texel_ray(s, t[0], t[1]),
                                   glm::dvec3(s.sun_to), 1.0);
        for (std::uint32_t k = 0; k < ap::k_slices; ++k) {
            const glm::vec4 v = volume_texel(*rb, t[0], t[1], k);
            for (int c = 0; c < 3; ++c) {
                EXPECT_NEAR(v[c], ref[k][c], 2e-3 * ref[k][c] + 1e-6)
                    << "texel (" << t[0] << ", " << t[1] << ") slice " << k << " channel " << c;
            }
        }
    }
    // Rayleigh makes the far air blue.
    const glm::vec4 far = volume_texel(*rb, 16, 16, ap::k_slices - 1);
    EXPECT_GT(far.b, far.r);
}

// An opaque wall 4 km away takes col * T + S of the volume at its distance
// (the composite's trilinear lookup, mirrored on the read-back volume). Over
// a black background the composite is S alone (a few thousandths at 4 km);
// over a bright one T dominates. The HDR is fp16 (relative 2^-11) and the
// filtering of fp16 texels is exact in float32, so 2e-3 relative plus 2e-5
// absolute bounds the difference in both.
TEST(GpuAerialPerspective, CompositeAppliesTheVolumeToOpaquePixels) {
    QUAT_REQUIRE_GPU(g);
    for (const glm::vec4 bg : {glm::vec4(0.0F, 0.0F, 0.0F, 1.0F), glm::vec4(0.2F, 0.5F, 1.0F, 1.0F)}) {
        VolumetricsScene s = clear_air_scene();
        s.background = bg;
        auto rb = render_and_read(*g, s);
        ASSERT_OK(rb);
        const glm::uvec2 c = rb->composite.centre();
        for (std::uint32_t y = c.y - 2; y <= c.y + 2; ++y) {
            for (std::uint32_t x = c.x - 2; x <= c.x + 2; ++x) {
                const quat::test::PixelRay ray = quat::test::pixel_ray(s, x, y);
                const double u = (x + 0.5) / s.extent.width;
                const double v = (y + 0.5) / s.extent.height;
                const glm::dvec4 a = ap::sample_volume(rb->volume, u, v, ray.dist * 0.001);
                const glm::vec3 got(rb->composite.rgba16f(x, y));
                for (int k = 0; k < 3; ++k) {
                    const double want = bg[k] * a.a + a[k];
                    EXPECT_NEAR(got[k], want, 2e-3 * want + 2e-5)
                        << "background " << bg[k] << ", pixel (" << x << ", " << y
                        << ") channel " << k;
                }
            }
        }
        if (bg.b == 0.0F) {
            // The haze is visible at 4 km: there is in-scattering to check.
            EXPECT_GT(rb->composite.rgba16f(c.x, c.y).b, 1e-3F);
        }
    }
}
