// Auto-exposure: the luminance histogram measures uniform scenes, and the
// adapted value moves between frames at the configured rate (audit S1 A11).
//
// For the latter, frames alternate between two ExposurePass instances (the
// engine's two frame-in-flight slots) sharing one ExposureState. The adapted
// luminance must follow a single exponential with the configured time
// constant, advanced by each frame's dt — with per-slot state each slot adapted
// on its own (half the rate) and consecutive frames alternated between the two
// values.

#include <cmath>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/ambient_illuminance.hpp"
#include "engine/renderer/exposure_pass.hpp"
#include "engine/renderer/photometry.hpp"
#include "engine/renderer/render_settings.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_commands.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using engine::core::Error;

constexpr VkFormat   k_hdr_format = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkExtent2D k_extent{32, 32};

[[nodiscard]] std::unexpected<Error> fail(std::string what) {
    return std::unexpected(Error{std::move(what)});
}

// A uniform HDR image the exposure pass measures.
class HdrImage {
public:
    [[nodiscard]] static std::expected<HdrImage, Error> create(quat::test::GpuContext& g) {
        HdrImage out;
        out.g_ = &g;
        auto img = g.allocator.create_image(
            k_hdr_format, k_extent, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        if (!img) return std::unexpected(img.error());
        auto view = rhi::create_image_view(g.device.handle(), img->handle(), k_hdr_format);
        if (!view) return std::unexpected(view.error());
        out.image_ = std::move(*img);
        out.view_ = std::move(*view);
        return out;
    }

    // Fill with grey `value`, run one exposure frame advancing by `dt` and
    // return the shared adapted luminance afterwards.
    [[nodiscard]] std::expected<float, Error> frame(r::ExposurePass& pass, float value, float dt,
                                                    r::ExposureMetering metering = {}) {
        const VkImage image = image_.handle();
        const bool filled = quat::test::submit_blocking(g_->device, [&](VkCommandBuffer cmd) {
            quat::test::image_barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT,
                                      VK_IMAGE_LAYOUT_UNDEFINED,
                                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                      VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0,
                                      VK_PIPELINE_STAGE_2_CLEAR_BIT,
                                      VK_ACCESS_2_TRANSFER_WRITE_BIT);
            VkClearColorValue c{};
            c.float32[0] = c.float32[1] = c.float32[2] = value;
            c.float32[3] = 1.0F;
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &range);
            quat::test::image_barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT,
                                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                      VK_PIPELINE_STAGE_2_CLEAR_BIT,
                                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                      VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        });
        if (!filled) return fail("exposure test: fill failed");

        rhi::TransientImagePool pool(g_->device, g_->allocator);
        rhi::RenderGraph graph(pool);
        constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        const rhi::ResourceHandle hdr = graph.import_image("test_hdr", image, view_.handle(),
                                                           k_hdr_format, k_extent, ro, ro);
        metering.pre_exposure = pre_exposure_;
        if (auto a = pass.add_to_graph(graph, hdr, k_extent, dt, metering); !a) {
            return std::unexpected(a.error());
        }
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        const bool ran = quat::test::submit_blocking(
            g_->device, [&](VkCommandBuffer cmd) { graph.execute(cmd); });
        if (!ran) return fail("exposure test: frame submit failed");
        return pass.adapted_luminance();
    }

    // The pre-exposure the next frames' images are measured with (the image
    // holds luminance x pre).
    void set_pre_exposure(float pre) { pre_exposure_ = pre; }

private:
    quat::test::GpuContext* g_ = nullptr;
    float                   pre_exposure_ = 1.0F;
    rhi::GpuImage           image_;
    rhi::ImageView          view_;
};

} // namespace

TEST(GpuExposure, SharedStateAdaptsWithConfiguredTimeConstant) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    constexpr float k_dim = 0.25F;
    constexpr float k_bright = 2.0F;
    constexpr float k_instant = 1000.0F; // dt >> tau: fully adapted in one frame

    // Reference: what the histogram measures for each scene (fully adapted).
    auto reference = r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(reference);
    auto l_dim = hdr->frame(*reference, k_dim, k_instant);
    ASSERT_OK(l_dim);
    auto l_bright = hdr->frame(*reference, k_bright, k_instant);
    ASSERT_OK(l_bright);
    ASSERT_GT(*l_bright, *l_dim * 2.0F) << "histogram does not separate the scenes";

    // Two slots, one shared state.
    auto state = r::ExposureState::create(g->device, g->allocator);
    ASSERT_OK(state);
    auto slot_a =
        r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir, *state);
    auto slot_b =
        r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir, *state);
    ASSERT_OK(slot_a);
    ASSERT_OK(slot_b);
    EXPECT_EQ(slot_a->exposure_buffer_address(), slot_b->exposure_buffer_address());
    r::ExposurePass* slots[2] = {&*slot_a, &*slot_b};

    // Adapted to the dim scene, then the scene brightens: after n frames of dt
    // the adapted log luminance is log l_bright + (log l_dim - log l_bright) *
    // exp(-n dt / tau) (R22.2.1 adapts in the log domain, as the eye's
    // response is logarithmic), whichever slot recorded each frame.
    auto seeded = hdr->frame(*slots[0], k_dim, k_instant);
    ASSERT_OK(seeded);
    EXPECT_NEAR(*seeded, *l_dim, *l_dim * 1e-3F);

    constexpr float k_dt = 0.1F;
    for (int n = 1; n <= 10; ++n) {
        auto adapted = hdr->frame(*slots[n % 2], k_bright, k_dt);
        ASSERT_OK(adapted) << "frame " << n;
        const float expected = std::exp2(
            std::log2(*l_bright) + (std::log2(*l_dim) - std::log2(*l_bright)) *
                                       std::exp(-static_cast<float>(n) * k_dt /
                                                r::ExposurePass::k_adaptation_tau));
        EXPECT_NEAR(*adapted, expected, expected * 0.01F) << "frame " << n;
        EXPECT_FLOAT_EQ(slot_a->adapted_luminance(), slot_b->adapted_luminance());
    }
}

// R22.2.1 review: the frame's pre-exposure must not depend on which slot
// the GPU finished last. Each slot's completed_exposure() is the exposure
// its own last frame computed, even after the other slot has moved the
// shared state on.
TEST(GpuExposure, EachSlotSnapshotsItsOwnFramesExposure) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    auto state = r::ExposureState::create(g->device, g->allocator);
    ASSERT_OK(state);
    auto slot_a =
        r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir, *state);
    auto slot_b =
        r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir, *state);
    ASSERT_OK(slot_a);
    ASSERT_OK(slot_b);
    EXPECT_EQ(slot_a->completed_exposure(), 1.0F); // nothing recorded yet

    ASSERT_OK(hdr->frame(*slot_a, 0.25F, 1000.0F));
    const float dim = slot_a->exposure();
    EXPECT_FLOAT_EQ(slot_a->completed_exposure(), dim);
    ASSERT_OK(hdr->frame(*slot_b, 2.0F, 1000.0F));
    const float bright = slot_b->exposure();
    ASSERT_GT(dim, bright * 2.0F) << "the scenes do not separate";
    // The shared state follows the latest frame; each snapshot keeps its own.
    EXPECT_FLOAT_EQ(slot_a->exposure(), bright);
    EXPECT_FLOAT_EQ(slot_a->completed_exposure(), dim);
    EXPECT_FLOAT_EQ(slot_b->completed_exposure(), bright);
}

// A uniform grey 0.25 scene (luminance 0.25), fully adapted in one frame: the
// histogram measures it and the adapted luminance tracks it.
TEST(GpuExposure, AdaptsToADimScenesLuminance) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    auto pass = r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto dim = hdr->frame(*pass, 0.25F, 1000.0F);
    ASSERT_OK(dim);
    EXPECT_GE(*dim, 0.15F);
    EXPECT_LE(*dim, 0.45F);
}

// A bright scene (2.0) after the dim one pulls the adapted luminance well up.
TEST(GpuExposure, BrightSceneRaisesTheAdaptedLuminance) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    auto pass = r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto dim = hdr->frame(*pass, 0.25F, 1000.0F);
    ASSERT_OK(dim);
    auto bright = hdr->frame(*pass, 2.0F, 1000.0F);
    ASSERT_OK(bright);
    EXPECT_GT(*bright, *dim + 0.5F);
}

// R22.2.1 review: a fade to black after a seeded scene must not jump the
// exposure to the underexposure guess (a white flash when the picture
// returns). Black frames adapt toward it with the usual time constant: the
// guess is k_underexposed_step_ev below the darkest luminance the frame
// could have held (2^-14 at pre-exposure 1).
TEST(GpuExposure, BlackFramesAfterASeededSceneAdaptAtTheUsualRate) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    auto pass = r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    auto seeded = hdr->frame(*pass, 0.25F, 1000.0F);
    ASSERT_OK(seeded);
    const float start = std::log2(*seeded);
    const float guess = -14.0F - r::photometry::k_underexposed_step_ev;
    constexpr float k_dt = 1.0F / 30.0F;
    for (int n = 1; n <= 10; ++n) {
        auto adapted = hdr->frame(*pass, 0.0F, k_dt);
        ASSERT_OK(adapted) << "frame " << n;
        const float expected =
            guess + (start - guess) * std::exp(-static_cast<float>(n) * k_dt /
                                               r::ExposurePass::k_adaptation_tau);
        EXPECT_NEAR(std::log2(*adapted), expected, 0.01F) << "frame " << n;
    }
    // A third of a second of black darkens by a few EV, not the 16 EV jump.
    EXPECT_LT(start - std::log2(pass->adapted_luminance()), 5.0F);
}

// R22.2.1: the engine's loop — each frame's HDR is pre-exposed with the
// previous frame's exposure — converges from a fresh state on a grey card
// under a 10⁻³ lux night and under a 10⁵ lux noon: the exposure reaches the
// meter's CPU reference (photometry::auto_exposure) and the pre-exposed
// image ends at display scale, far from RGBA16F's limits. The night starts
// below what the first frame's pre-exposure can hold (the image clears to
// 0), so it also covers the meter's underexposure ramp.
TEST(GpuExposure, ConvergesFromAMillilxNightToAHundredKiloluxNoon) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    const r::ExposureSettings settings;
    for (const float lux : {1e-3F, 1e5F}) {
        auto pass = r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir);
        ASSERT_OK(pass);
        const float scene = 0.18F * lux / 3.14159265F / r::photometry::k_nits_per_unit;
        float pre = 1.0F;
        for (int frame = 0; frame < 300; ++frame) { // 10 s at 30 fps, ~9 time constants
            hdr->set_pre_exposure(pre);
            auto adapted = hdr->frame(*pass, scene * pre, 1.0F / 30.0F);
            ASSERT_OK(adapted) << lux << " lux, frame " << frame;
            pre = pass->exposure();
        }
        const float expected = r::photometry::auto_exposure(scene, settings.key, true,
                                                            settings.min_ev100,
                                                            settings.max_ev100);
        // One histogram bin (0.157 EV) of quantisation plus RGBA16F rounding.
        EXPECT_NEAR(std::log2(pass->exposure()), std::log2(expected), 0.2F) << lux << " lux";
        EXPECT_NEAR(std::log2(pass->adapted_luminance()), std::log2(scene), 0.2F)
            << lux << " lux";
        // Display scale: the adaptive key (0.18 by day, dimmer by night).
        EXPECT_GT(scene * pre, 0.002F) << lux << " lux";
        EXPECT_LT(scene * pre, 0.25F) << lux << " lux";
    }
}

// #211: the dusk compensation runs from the sun to the exposure. A
// world-clock sunset (sun_intensity 3, 2.5 deg up through the atmosphere)
// is exposed darker than the same frame without the compensation by the
// curve's amount (dusk_compensation_ev x dusk_weight of the estimated
// illuminance), and a noon sun is not compensated. Breaking the estimate,
// the curve or its wiring into the pass fails here.
TEST(GpuExposure, DuskCompensationDarkensTheWorldClockSunset) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    const auto exposure = [&](r::photometry::SunIllumination sun,
                              float dusk_ev) -> std::expected<float, Error> {
        auto pass = r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir);
        if (!pass) return std::unexpected(pass.error());
        r::ExposureMetering m;
        m.sun = sun;
        m.dusk_compensation_ev = dusk_ev;
        m.reset = true;
        auto adapted = hdr->frame(*pass, 0.05F, 1000.0F, m);
        if (!adapted) return std::unexpected(adapted.error());
        return pass->exposure();
    };
    const float dusk_ev = r::RenderSettings{}.exposure.dusk_compensation_ev;
    ASSERT_LT(dusk_ev, 0.0F);

    const r::photometry::SunIllumination sunset{2.5F, 3.0F, true};
    const float weight =
        r::photometry::dusk_weight(r::photometry::estimate_ambient_illuminance_lux(sunset));
    ASSERT_GT(weight, 0.5F);
    auto compensated = exposure(sunset, dusk_ev);
    ASSERT_OK(compensated);
    auto plain = exposure(sunset, 0.0F);
    ASSERT_OK(plain);
    EXPECT_NEAR(std::log2(*compensated / *plain), dusk_ev * weight, 0.02F);

    const r::photometry::SunIllumination noon{64.6F, 3.0F, true};
    auto noon_compensated = exposure(noon, dusk_ev);
    ASSERT_OK(noon_compensated);
    auto noon_plain = exposure(noon, 0.0F);
    ASSERT_OK(noon_plain);
    EXPECT_NEAR(std::log2(*noon_compensated / *noon_plain), 0.0F, 0.02F);
}

// #214 review: the eye adapts to the dusk compensation like to the
// luminance. A time-of-day jump (time_set from noon to a world-clock sunset)
// on a seeded meter eases the compensation in with the adaptation time
// constant instead of stepping the exposure in one frame; a reset (a cut,
// or every frame of a settled capture) applies it at once.
TEST(GpuExposure, DuskCompensationAdaptsWithTheEye) {
    QUAT_REQUIRE_GPU(g);
    auto hdr = HdrImage::create(*g);
    ASSERT_OK(hdr);
    auto pass = r::ExposurePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    const float dusk_ev = r::photometry::k_default_dusk_compensation_ev;
    const r::photometry::SunIllumination noon{64.6F, 3.0F, true};
    const r::photometry::SunIllumination sunset{2.5F, 3.0F, true};
    const float target =
        dusk_ev *
        r::photometry::dusk_weight(r::photometry::estimate_ambient_illuminance_lux(sunset));
    ASSERT_LT(target, -0.3F);

    r::ExposureMetering m;
    m.dusk_compensation_ev = dusk_ev;
    m.sun = noon;
    m.reset = true;
    ASSERT_OK(hdr->frame(*pass, 0.05F, 0.0F, m)); // seeded at noon: no compensation
    EXPECT_NEAR(pass->state().dusk_ev(), 0.0F, 1e-4F);
    const float noon_exposure = pass->exposure();

    // time_set to sunset, one 0.1 s frame later: a tenth of a time constant.
    m.reset = false;
    m.sun = sunset;
    constexpr float dt = 0.1F;
    ASSERT_OK(hdr->frame(*pass, 0.05F, dt, m));
    const float eased = target * (1.0F - std::exp(-dt / m.adaptation_tau));
    EXPECT_NEAR(pass->state().dusk_ev(), eased, 0.01F);
    EXPECT_NEAR(std::log2(pass->exposure() / noon_exposure), eased, 0.02F);

    // Many time constants later it has arrived.
    ASSERT_OK(hdr->frame(*pass, 0.05F, 100.0F, m));
    EXPECT_NEAR(pass->state().dusk_ev(), target, 0.01F);

    // A cut applies the compensation at once.
    m.sun = noon;
    m.reset = true;
    ASSERT_OK(hdr->frame(*pass, 0.05F, dt, m));
    EXPECT_NEAR(pass->state().dusk_ev(), 0.0F, 1e-4F);
}
