// The aerial perspective volume on the GPU (R27.4): read back after one
// pass and checked against the CPU reference integration
// (atmosphere_reference.hpp) driven by the device's own read-back LUTs, so
// the comparison isolates the march (its sub-steps, the height fog, the
// camera's altitude and the medium) from the LUT bakes. Also: a medium
// change rebakes the LUTs and reaches the volume, and the air thins with the
// camera's altitude.

#include <algorithm>
#include <array>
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
#include "support/sky_reference.hpp"

namespace {

namespace r = engine::renderer;
namespace ref = engine::renderer::atmosphere_ref;
using engine::core::Error;

constexpr std::uint32_t k_n = r::aerial_perspective_size;
constexpr std::uint32_t k_slices = r::aerial_perspective_slices;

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
        return quat::test::read_light_field(*g_, *atmosphere_);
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

// R27.4: the sky-view LUT against the CPU reference (atmosphere_ref::
// integrate_sky_ray at 4000 steps, through the device's LUTs) just above
// and just below the true horizon and 3 deg down, toward, across and away
// from the sun, from a camera 3 km up (its horizon 1.76 deg below level,
// the ray below meeting land ~110 km away) under a high sun and in
// twilight (the default 200 m view in twilight: atmosphere_ground_test).
// The old 200 m mapping
// read the nadir row for every ground ray (a flat band, #13), which misses
// the reference by tens of percent.
TEST(GpuAerialPerspective, SkyViewHorizonMatchesTheReference) {
    QUAT_REQUIRE_GPU(g);
    ApRig rig(*g);
    ASSERT_OK(rig.init());
    r::AtmosphereSettings s;
    s.world_origin_altitude_m = 0.0F;
    const r::AtmosphereMediumGpu medium = r::make_atmosphere_medium(s);
    const float pi = glm::pi<float>();
    const auto elevated = [](float deg) {
        return glm::vec3(std::cos(glm::radians(deg)), std::sin(glm::radians(deg)), 0.0F);
    };
    struct Case {
        float     height_m;
        glm::vec3 sun;
    };
    const std::array<Case, 2> cases{{
        {3000.0F, glm::normalize(glm::vec3(0.4F, 0.6F, 0.2F))}, // ~37 deg up
        {3000.0F, elevated(-3.0F)},
    }};
    const float radius_3km = r::atmosphere_camera_radius_km(s, 3000.0F);
    EXPECT_NEAR(glm::degrees(quat::test::horizon_zenith(radius_3km)) - 90.0F, 1.76F, 0.02F);
    float worst = 0.0F;
    for (const Case& c : cases) {
        const float radius = r::atmosphere_camera_radius_km(s, c.height_m);
        ASSERT_OK(rig.atmosphere().ensure_skyview(c.sun, {}, {medium, radius}));
        EXPECT_FLOAT_EQ(rig.atmosphere().skyview_radius_km(), radius);
        auto lut = quat::test::read_skyview(*g, rig.atmosphere());
        ASSERT_OK(lut);
        auto light = rig.light_field();
        ASSERT_OK(light);
        const float horizon = quat::test::horizon_zenith(radius);
        for (const float azimuth : {0.0F, 0.6F, 1.6F, 2.8F, pi}) {
            for (const float zenith : {horizon - glm::radians(0.3F), horizon + glm::radians(0.3F),
                                       pi * 0.5F + glm::radians(3.0F)}) {
                const quat::test::SkyViewCheck k =
                    quat::test::skyview_error(*lut, *light, medium, radius, c.sun, zenith, azimuth);
                ASSERT_GT(std::max(k.want.r, std::max(k.want.g, k.want.b)), 0.0F);
                worst = std::max(worst, k.error);
                // 32 midpoint steps against 4000, bilinear texels, fp16: 3 %.
                EXPECT_LT(k.error, 0.03F)
                    << c.height_m << " m, sun " << glm::degrees(std::asin(c.sun.y)) << " deg, azimuth "
                    << azimuth << ", zenith " << glm::degrees(zenith) << ": got " << k.got.r << ","
                    << k.got.g << "," << k.got.b << " want " << k.want.r << "," << k.want.g << ","
                    << k.want.b;
            }
        }
    }
    std::printf("[skyview] worst relative error near the horizon: %.4f\n", worst);
}
