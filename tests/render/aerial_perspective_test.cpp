// The aerial perspective volume on the GPU (R27.4): read back after one
// pass and checked against the CPU reference integration
// (atmosphere_reference.hpp) driven by the device's own read-back LUTs, so
// the comparison isolates the march (its sub-steps, the height fog, the
// camera's altitude and the medium) from the LUT bakes. Also: a medium
// change rebakes the LUTs and reaches the volume, and the air thins with the
// camera's altitude.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/aerial_perspective_pass.hpp"
#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/atmosphere_reference.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace ref = engine::renderer::atmosphere_ref;
using engine::core::Error;

constexpr std::uint32_t k_n = r::aerial_perspective_size;
constexpr std::uint32_t k_slices = r::aerial_perspective_slices;

// A read-back RGBA16F LUT, sampled bilinearly with clamp-to-edge like the
// device's sampler.
struct HostLut {
    std::vector<glm::vec4> texels;
    VkExtent2D             extent{};

    [[nodiscard]] glm::vec3 sample(glm::vec2 uv) const {
        const glm::vec2 p = uv * glm::vec2(extent.width, extent.height) - 0.5F;
        const glm::vec2 f = p - glm::floor(p);
        const auto at = [&](int x, int y) {
            x = std::clamp(x, 0, static_cast<int>(extent.width) - 1);
            y = std::clamp(y, 0, static_cast<int>(extent.height) - 1);
            return glm::vec3(texels[static_cast<std::size_t>(y) * extent.width + x]);
        };
        const int x0 = static_cast<int>(std::floor(p.x));
        const int y0 = static_cast<int>(std::floor(p.y));
        return glm::mix(glm::mix(at(x0, y0), at(x0 + 1, y0), f.x),
                        glm::mix(at(x0, y0 + 1), at(x0 + 1, y0 + 1), f.x), f.y);
    }
};

struct Camera {
    glm::vec3 position{0.0F, 2000.0F, 0.0F};
    glm::vec3 target{0.0F, 1700.0F, -10000.0F}; // looking north, a little down
};

[[nodiscard]] glm::mat4 inv_view_proj(const Camera& c) {
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 16.0F / 9.0F, 0.5F, 100000.0F);
    proj[1][1] *= -1.0F;
    return glm::inverse(proj * glm::lookAt(c.position, c.target, glm::vec3(0, 1, 0)));
}

class ApRig {
public:
    explicit ApRig(quat::test::GpuContext& g) : g_(&g) {}

    [[nodiscard]] std::expected<void, Error> init() {
        auto atmos = r::AtmospherePass::create(g_->device, g_->allocator, g_->cache, g_->shader_dir);
        if (!atmos) return std::unexpected(atmos.error());
        atmosphere_.emplace(std::move(*atmos));
        auto ap = r::AerialPerspectivePass::create(g_->device, g_->allocator, g_->cache,
                                                   g_->shader_dir);
        if (!ap) return std::unexpected(ap.error());
        ap_.emplace(std::move(*ap));
        return {};
    }

    r::AtmospherePass& atmosphere() { return *atmosphere_; }

    // Runs the volume for `in` (its LUT views filled in here) and reads it
    // back: k_n x k_n x k_slices texels, x fastest, then y, then slice.
    [[nodiscard]] std::expected<std::vector<glm::vec4>, Error> run(r::AerialPerspectiveInputs in) {
        in.transmittance = atmosphere_->transmittance_view();
        in.multiscatter = atmosphere_->multiscatter_view();
        engine::rhi::TransientImagePool pool(g_->device, g_->allocator);
        engine::rhi::RenderGraph graph(pool);
        auto volume = ap_->add_to_graph(graph, in);
        if (!volume) return std::unexpected(volume.error());
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(k_n) * k_n * k_slices * 8;
        auto rb = quat::test::host_readback_buffer(g_->allocator, bytes);
        if (!rb) return std::unexpected(rb.error());
        const VkBuffer dst = rb->handle();
        const engine::rhi::ResourceHandle v = *volume;
        (void)graph.add_pass("test_ap_readback", engine::rhi::PassType::transfer)
            .reads(v, engine::rhi::ResourceUsage::transfer_src)
            .execute([=](engine::rhi::PassContext& ctx) {
                VkBufferImageCopy region{};
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                region.imageExtent = {k_n, k_n, k_slices};
                vkCmdCopyImageToBuffer(ctx.cmd(), ctx.resolve(v).image,
                                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1, &region);
            });
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g_->device, [&](VkCommandBuffer cmd) {
            graph.execute(cmd);
            quat::test::transfer_to_host_barrier(cmd);
        });
        if (!done) return std::unexpected(done.error());
        if (auto inv = rb->invalidate_mapped(); !inv) return std::unexpected(inv.error());
        std::vector<std::uint16_t> half(static_cast<std::size_t>(bytes / 2));
        std::memcpy(half.data(), rb->mapped(), bytes);
        std::vector<glm::vec4> out(half.size() / 4);
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = {glm::unpackHalf1x16(half[4 * i]), glm::unpackHalf1x16(half[4 * i + 1]),
                      glm::unpackHalf1x16(half[4 * i + 2]), glm::unpackHalf1x16(half[4 * i + 3])};
        }
        return out;
    }

    // The device's transmittance and multiple-scattering LUTs as a light field.
    [[nodiscard]] std::expected<ref::LightField, Error> light_field() {
        constexpr VkExtent2D te = r::AtmospherePass::transmittance_extent;
        constexpr VkExtent2D me = r::AtmospherePass::multiscatter_extent;
        auto t = quat::test::read_rgba16f(*g_, atmosphere_->transmittance_image(), 0, 0, te.width,
                                          te.height);
        if (!t) return std::unexpected(t.error());
        auto m = quat::test::read_rgba16f(*g_, atmosphere_->multiscatter_image(), 0, 0, me.width,
                                          me.height);
        if (!m) return std::unexpected(m.error());
        constexpr VkExtent2D ie = r::AtmospherePass::sky_irradiance_extent;
        auto i = quat::test::read_rgba32f(*g_, atmosphere_->sky_irradiance_image(), 0, 0, ie.width,
                                          ie.height);
        if (!i) return std::unexpected(i.error());
        const HostLut trans{std::move(*t), te};
        const HostLut multi{std::move(*m), me};
        std::vector<glm::vec4> irr = std::move(*i);
        ref::LightField f;
        f.transmittance = [trans](float rr, float mu) {
            return trans.sample(ref::transmittance_uv(rr, mu));
        };
        f.multiscatter = [multi](float rr, float mu) {
            return multi.sample(ref::multiscatter_uv(rr, mu));
        };
        // lib/atmosphere.slang sample_sky_irradiance: geometric interpolation
        // over mu in [-0.5, 1].
        f.sky_irradiance = [irr = std::move(irr)](float mu) {
            const float n = static_cast<float>(irr.size() - 1);
            const float x = std::clamp((mu + 0.5F) / 1.5F, 0.0F, 1.0F) * n;
            const auto i0 = std::min(static_cast<std::size_t>(x), irr.size() - 2);
            const float f = x - static_cast<float>(i0);
            const glm::vec3 a = glm::max(glm::vec3(irr[i0]), glm::vec3(1e-30F));
            const glm::vec3 b = glm::max(glm::vec3(irr[i0 + 1]), glm::vec3(1e-30F));
            return glm::exp2(glm::mix(glm::log2(a), glm::log2(b), f));
        };
        return f;
    }

private:
    quat::test::GpuContext*                  g_;
    std::optional<r::AtmospherePass>         atmosphere_;
    std::optional<r::AerialPerspectivePass>  ap_;
};

[[nodiscard]] r::AerialPerspectiveInputs inputs(const Camera& cam, const r::AtmosphereSettings& s,
                                                float fog_density) {
    r::AerialPerspectiveInputs in;
    in.inv_view_proj = inv_view_proj(cam);
    const float e = glm::radians(25.0F);
    in.sun_to = glm::normalize(glm::vec3(0.3F * std::cos(e), std::sin(e), -std::cos(e)));
    in.sun_irradiance = 1.0F;
    in.moon_to = glm::normalize(glm::vec3(-0.5F, 0.4F, 0.2F));
    in.moon_irradiance = 0.02F;
    in.medium = r::make_atmosphere_medium(s);
    in.camera_radius_km = r::atmosphere_camera_radius_km(s, cam.position.y);
    in.camera_y_m = cam.position.y;
    in.fog_extinction = fog_density;
    in.fog_height_falloff = 0.003F;
    in.fog_base_height_m = 600.0F;
    in.fog_anisotropy = 0.5F;
    in.fog_albedo = glm::vec3(0.9F);
    in.fog_start_m = 1000.0F;
    in.fog_sun_radiance = glm::vec3(6.0F, 5.6F, 5.0F);
    in.fog_ambient = glm::vec3(0.4F, 0.5F, 0.7F);
    in.sky_scale = 8.0F;
    return in;
}

[[nodiscard]] glm::vec4 texel(const std::vector<glm::vec4>& v, std::uint32_t x, std::uint32_t y,
                              std::uint32_t z) {
    return v[(static_cast<std::size_t>(z) * k_n + y) * k_n + x];
}

} // namespace

// Every slice of a set of columns (up, level and down rays) against the CPU
// reference with the device's LUTs. The bounds: the volume is stored as
// RGBA16F (relative precision 2^-11 ~ 0.05 %), and the device samples the
// LUTs with its own filtering weights (lavapipe quantises sub-texel
// positions to 8 bits: up to 1/256 of a texel's difference, a fraction of a
// percent for these smooth LUTs). 1 % in-scattering and 0.004 transmittance
// leave a margin over both while catching any real difference in the march
// (a wrong sub-step, fog start or altitude moves values by several %).
TEST(GpuAerialPerspective, MatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    ApRig rig(*g);
    ASSERT_OK(rig.init());
    const Camera cam;
    const r::AerialPerspectiveInputs in = inputs(cam, r::AtmosphereSettings{}, 0.0006F);
    auto volume = rig.run(in);
    ASSERT_OK(volume);
    auto light = rig.light_field();
    ASSERT_OK(light);
    const r::ApFrameGpu frame = r::make_ap_frame(in);

    float worst_lum = 0.0F;
    float worst_trans = 0.0F;
    for (const glm::uvec2 col : {glm::uvec2(16, 4), glm::uvec2(16, 16), glm::uvec2(3, 20),
                                 glm::uvec2(28, 28), glm::uvec2(10, 31)}) {
        const glm::vec2 uv = (glm::vec2(col) + 0.5F) / static_cast<float>(k_n);
        const glm::vec3 dir = ref::ap_view_ray(frame.inv_view_proj, uv);
        const auto cpu = ref::integrate_column(frame, dir, *light, 2);
        for (std::uint32_t z = 0; z < k_slices; ++z) {
            const glm::vec4 gpu = texel(*volume, col.x, col.y, z);
            const glm::vec3 lum = cpu[z].luminance;
            const float trans = (cpu[z].transmittance.r + cpu[z].transmittance.g +
                                 cpu[z].transmittance.b) / 3.0F;
            const float scale = std::max(lum.r, std::max(lum.g, lum.b));
            const glm::vec3 d = glm::abs(glm::vec3(gpu) - lum);
            const float rel = std::max(d.r, std::max(d.g, d.b)) / std::max(scale, 1e-5F);
            worst_lum = std::max(worst_lum, rel);
            worst_trans = std::max(worst_trans, std::abs(gpu.a - trans));
            EXPECT_LT(rel, 0.01F) << "column " << col.x << "," << col.y << " slice " << z
                                  << " gpu " << gpu.r << " cpu " << lum.r;
            EXPECT_NEAR(gpu.a, trans, 0.004F) << "column " << col.x << "," << col.y << " slice " << z;
            EXPECT_GE(gpu.a, 0.0F);
            EXPECT_LE(gpu.a, 1.0F);
        }
    }
    std::printf("[ap] worst relative in-scattering %.5f, transmittance %.5f\n", worst_lum,
                worst_trans);
}

// The volume's transmittance never increases along a column and stays in
// [0, 1]; its in-scattering never decreases (all columns, with fog).
TEST(GpuAerialPerspective, TransmittanceIsMonotonicInEveryColumn) {
    QUAT_REQUIRE_GPU(g);
    ApRig rig(*g);
    ASSERT_OK(rig.init());
    auto volume = rig.run(inputs(Camera{}, r::AtmosphereSettings{}, 0.001F));
    ASSERT_OK(volume);
    for (std::uint32_t y = 0; y < k_n; ++y) {
        for (std::uint32_t x = 0; x < k_n; ++x) {
            glm::vec4 prev(0.0F, 0.0F, 0.0F, 1.0F);
            for (std::uint32_t z = 0; z < k_slices; ++z) {
                const glm::vec4 v = texel(*volume, x, y, z);
                ASSERT_GE(v.a, 0.0F);
                // fp16 rounding: one ulp of slack.
                ASSERT_LE(v.a, prev.a + 1e-3F) << x << "," << y << " slice " << z;
                ASSERT_GE(v.g, prev.g * (1.0F - 1e-3F)) << x << "," << y << " slice " << z;
                prev = v;
            }
        }
    }
}

// A medium edit rebakes the LUTs (ensure_skyview with the new view) and the
// volume follows: five times the aerosols hide more of the far range.
TEST(GpuAerialPerspective, MediumChangeRebakesAndHazes) {
    QUAT_REQUIRE_GPU(g);
    ApRig rig(*g);
    ASSERT_OK(rig.init());
    const Camera cam;
    const glm::vec3 sun = glm::normalize(glm::vec3(0.2F, 0.5F, -0.8F));
    r::AtmosphereSettings clear;
    ASSERT_OK(rig.atmosphere().ensure_skyview(
        sun, {}, {r::make_atmosphere_medium(clear), r::atmosphere_camera_radius_km(clear, 2000.0F)}));
    auto a = rig.run(inputs(cam, clear, 0.0F));
    ASSERT_OK(a);
    r::AtmosphereSettings hazy;
    hazy.mie_density = 5.0F;
    const r::AtmosphereMediumGpu hazy_medium = r::make_atmosphere_medium(hazy);
    ASSERT_OK(rig.atmosphere().ensure_skyview(
        sun, {}, {hazy_medium, r::atmosphere_camera_radius_km(hazy, 2000.0F)}));
    EXPECT_EQ(rig.atmosphere().medium(), hazy_medium);
    auto b = rig.run(inputs(cam, hazy, 0.0F));
    ASSERT_OK(b);
    // A level ray, ~39 km out: hazier with more aerosols, and the hazy
    // volume equals the reference integrated through the rebaked LUTs (so
    // the new medium reached both the LUTs and the march).
    const glm::vec4 ta = texel(*a, 16, 12, 20);
    const glm::vec4 tb = texel(*b, 16, 12, 20);
    EXPECT_LT(tb.a, ta.a - 0.02F);
    EXPECT_GT(tb.r, ta.r);
    auto light = rig.light_field();
    ASSERT_OK(light);
    const r::AerialPerspectiveInputs hin = inputs(cam, hazy, 0.0F);
    const r::ApFrameGpu frame = r::make_ap_frame(hin);
    const glm::vec3 dir = ref::ap_view_ray(frame.inv_view_proj, (glm::vec2(16, 12) + 0.5F) / 32.0F);
    const auto cpu = ref::integrate_column(frame, dir, *light, 2);
    const float cpu_t = (cpu[20].transmittance.r + cpu[20].transmittance.g + cpu[20].transmittance.b) / 3.0F;
    EXPECT_NEAR(tb.a, cpu_t, 0.004F);
    EXPECT_NEAR(tb.r, cpu[20].luminance.r, 0.01F * cpu[20].luminance.r);
    // The rebaked LUT agrees with direct quadrature in the new medium.
    const glm::vec3 lut = light->transmittance(r::atmosphere_ground_radius_km + 0.5F, 0.05F);
    const glm::vec3 exact =
        ref::transmittance_to_top(hazy_medium, r::atmosphere_ground_radius_km + 0.5F, 0.05F);
    EXPECT_NEAR(lut.g, exact.g, 0.02F);
}

// The camera's altitude reaches the march: from 3 km a level ray crosses
// far thinner air than from 2 m.
TEST(GpuAerialPerspective, HighCameraSeesThroughThinnerAir) {
    QUAT_REQUIRE_GPU(g);
    ApRig rig(*g);
    ASSERT_OK(rig.init());
    r::AtmosphereSettings s;
    s.world_origin_altitude_m = 0.0F;
    Camera low;
    low.position = {0.0F, 2.0F, 0.0F};
    low.target = {0.0F, 2.0F, -100.0F};
    Camera high;
    high.position = {0.0F, 3000.0F, 0.0F};
    high.target = {0.0F, 3000.0F, -100.0F};
    auto a = rig.run(inputs(low, s, 0.0F));
    ASSERT_OK(a);
    auto b = rig.run(inputs(high, s, 0.0F));
    ASSERT_OK(b);
    const glm::vec4 ta = texel(*a, 16, 16, 24);
    const glm::vec4 tb = texel(*b, 16, 16, 24);
    EXPECT_GT(tb.a, ta.a);
    EXPECT_LT(tb.b, ta.b);
}

namespace {

// lib/atmosphere.slang's sky-view uv mapping for a view from radius `r`.
[[nodiscard]] glm::vec2 skyview_uv(float view_zenith, float azimuth, float r) {
    const float pi = glm::pi<float>();
    const float zh = pi * 0.5F + std::acos(std::clamp(r::atmosphere_ground_radius_km / r, -1.0F, 1.0F));
    float v = 0.0F;
    if (view_zenith < zh) {
        v = 0.5F * (1.0F - std::sqrt(std::clamp(1.0F - view_zenith / zh, 0.0F, 1.0F)));
    } else {
        v = 0.5F + 0.5F * std::sqrt(std::clamp((view_zenith - zh) / (pi - zh), 0.0F, 1.0F));
    }
    return {azimuth / pi, v};
}

} // namespace

// R27.4: the sky-view LUT seen from a camera 3 km up, under a high sun and
// in twilight. Its horizon is the one seen from 3 km (1.76 deg below level),
// and the pass reports that radius for its consumers.
// Just above and just below the true horizon (the ray below meets land
// ~110 km away) and 3 deg down (past a 40 km terrain), every texel equals
// the sky-view integral computed on the CPU (atmosphere_ref::
// integrate_sky_ray at 4000 steps, through the device's LUTs). The old
// 200 m mapping read the nadir row for every ground ray (a flat band, #13),
// which misses the reference by tens of percent. The step across the
// horizon is physical: the ray above crosses ~1300 km of low air and gains
// more (multiply) scattered light than the ground ray, by ~10 %.
TEST(GpuAerialPerspective, SkyViewHorizonMatchesTheReferenceFromAltitude) {
    QUAT_REQUIRE_GPU(g);
    ApRig rig(*g);
    ASSERT_OK(rig.init());
    r::AtmosphereSettings s;
    s.world_origin_altitude_m = 0.0F;
    const r::AtmosphereMediumGpu medium = r::make_atmosphere_medium(s);
    const float radius = r::atmosphere_camera_radius_km(s, 3000.0F);
    const float pi = glm::pi<float>();
    const float horizon = pi * 0.5F + std::acos(r::atmosphere_ground_radius_km / radius);
    EXPECT_NEAR(glm::degrees(horizon) - 90.0F, 1.76F, 0.02F);
    constexpr VkExtent2D e = r::AtmospherePass::skyview_extent;
    float worst = 0.0F;
    // ~37 deg up, and 3 deg below the horizon (twilight: the sky glows where
    // the air far along the ray still sees the sun, the near ground does not).
    for (const glm::vec3 sun : {glm::normalize(glm::vec3(0.4F, 0.6F, 0.2F)),
                                glm::vec3(std::cos(glm::radians(-3.0F)), std::sin(glm::radians(-3.0F)),
                                          0.0F)}) {
        ASSERT_OK(rig.atmosphere().ensure_skyview(sun, {}, {medium, radius}));
        auto texels =
            quat::test::read_rgba16f(*g, rig.atmosphere().skyview_image(), 0, 0, e.width, e.height);
        ASSERT_OK(texels);
        EXPECT_FLOAT_EQ(rig.atmosphere().skyview_radius_km(), radius);
        // Decoded (lib/atmosphere.slang decode_skyview: rgb x 2^a, a constant).
        const float log_inv_scale = (*texels)[0].a;
        for (glm::vec4& t : *texels) {
            ASSERT_EQ(t.a, log_inv_scale);
            t = glm::vec4(glm::vec3(t) * std::exp2(t.a), 0.0F);
        }
        const HostLut lut{std::move(*texels), e};
        auto light = rig.light_field();
        ASSERT_OK(light);

        // The LUT's frame: the sun's azimuth is +X.
        const glm::vec3 sun_local(std::sqrt(1.0F - sun.y * sun.y), sun.y, 0.0F);
        for (const float azimuth : {0.6F, 1.6F, 2.8F}) { // toward, across and away from the sun
            for (const float zenith : {horizon - glm::radians(0.3F), horizon + glm::radians(0.3F),
                                       pi * 0.5F + glm::radians(3.0F)}) {
                const glm::vec3 dir(std::sin(zenith) * std::cos(azimuth), std::cos(zenith),
                                    std::sin(zenith) * std::sin(azimuth));
                const glm::vec3 want =
                    ref::integrate_sky_ray(medium, radius, dir, sun_local, *light, 4000);
                const glm::vec3 got = lut.sample(skyview_uv(zenith, azimuth, radius));
                const float scale = std::max(want.r, std::max(want.g, want.b));
                ASSERT_GT(scale, 0.0F);
                const glm::vec3 d = glm::abs(got - want) / scale;
                const float err = std::max(d.r, std::max(d.g, d.b));
                worst = std::max(worst, err);
                // 32 midpoint steps against 4000, bilinear texels, fp16: 3 %.
                EXPECT_LT(err, 0.03F) << "sun " << glm::degrees(std::asin(sun.y)) << " azimuth "
                                      << azimuth << " zenith " << glm::degrees(zenith) << ": got "
                                      << got.r << "," << got.g << "," << got.b << " want "
                                      << want.r << "," << want.g << "," << want.b;
            }
        }
    }
    std::printf("[skyview] worst relative error near the horizon from 3 km: %.4f\n", worst);
}
