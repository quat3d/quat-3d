// Image-based lighting maps, read back texel by texel: the blocking IblBaker's
// BRDF LUT, irradiance and prefiltered cubes, and the incrementally refreshed
// DynamicIbl probe responding to a sun move.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/cloud_noise_pass.hpp"
#include "engine/renderer/cloud_reference.hpp"
#include "engine/renderer/dynamic_ibl.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/photometry.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
using engine::core::Error;

constexpr std::uint32_t k_up_face = 2; // +Y cube face

[[nodiscard]] glm::vec4 face_centre(const std::vector<glm::vec4>& texels, std::uint32_t size) {
    return texels[static_cast<std::size_t>(size / 2) * size + size / 2];
}

// The baked maps read back once for the suite.
struct BakedMaps {
    std::vector<glm::vec4> brdf_lut;
    std::vector<glm::vec4> irradiance_up;  // +Y face
    std::vector<glm::vec4> prefiltered_up; // +Y face, mip 0 (mirror)
};

std::expected<BakedMaps, Error> bake_and_read(quat::test::GpuContext& g) {
    auto baker = r::IblBaker::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!baker) return std::unexpected(baker.error());
    auto maps = baker->bake(glm::normalize(glm::vec3(0.3F, 1.0F, 0.3F)));
    if (!maps) return std::unexpected(maps.error());
    BakedMaps out;
    auto lut = quat::test::read_rgba16f(g, maps->brdf_lut.handle(), 0, 0, r::ibl_brdf_lut_size,
                                        r::ibl_brdf_lut_size);
    if (!lut) return std::unexpected(lut.error());
    out.brdf_lut = std::move(*lut);
    auto irr = quat::test::read_rgba16f(g, maps->irradiance.handle(), 0, k_up_face,
                                        r::ibl_irradiance_size, r::ibl_irradiance_size);
    if (!irr) return std::unexpected(irr.error());
    out.irradiance_up = std::move(*irr);
    auto pre = quat::test::read_rgba16f(g, maps->prefiltered.handle(), 0, k_up_face,
                                        r::ibl_prefilter_size, r::ibl_prefilter_size);
    if (!pre) return std::unexpected(pre.error());
    out.prefiltered_up = std::move(*pre);
    return out;
}

const std::expected<BakedMaps, Error>& baked(quat::test::GpuContext& g) {
    static const std::expected<BakedMaps, Error> maps = bake_and_read(g);
    return maps;
}

// Points a DynamicIbl cycle at the atmosphere LUT sky for `sun_to`.
std::expected<r::IblCycleParams, Error> lut_sky(r::AtmospherePass& atmos, const glm::vec3& sun_to) {
    r::IblCycleParams p{};
    p.sun_to = glm::normalize(sun_to);
    p.clouds.enabled = false; // keep the zenith readback deterministic
    if (auto s = atmos.ensure_skyview(p.sun_to); !s) return std::unexpected(s.error());
    p.skyview = atmos.skyview_view();
    p.transmittance = atmos.transmittance_view();
    return p;
}

[[nodiscard]] std::expected<glm::vec3, Error> front_zenith(quat::test::GpuContext& g,
                                                           const r::DynamicIbl& probe) {
    auto irr = quat::test::read_rgba16f(g, probe.front_irradiance_image(), 0, k_up_face,
                                        r::ibl_irradiance_size, r::ibl_irradiance_size);
    if (!irr) return std::unexpected(irr.error());
    const glm::vec4 t = face_centre(*irr, r::ibl_irradiance_size);
    return glm::vec3(t) * std::exp2(t.a); // lib hdr.slang decode_ibl
}

// The dynamic probe through the atmosphere LUT path — its transmittance makes
// a near-horizon sun dim the whole sky strongly, an unambiguous signal (the
// procedural fallback's zenith barely depends on the sun): zenith irradiance
// at noon after the initial blocking cycle, then after one full incremental
// cycle with a dusk sun, run one step per graph as at runtime.
struct ProbeRun {
    glm::vec3 noon_zenith{0.0F};
    glm::vec3 dusk_zenith{0.0F};
    bool      flipped = false; // the front set changed when the cycle completed
};

std::expected<ProbeRun, Error> noon_then_dusk(quat::test::GpuContext& g) {
    auto atmos = r::AtmospherePass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!atmos) return std::unexpected(atmos.error());
    auto noon = lut_sky(*atmos, glm::vec3(0.3F, 1.0F, 0.3F));
    if (!noon) return std::unexpected(noon.error());
    auto probe = r::DynamicIbl::create(g.device, g.allocator, g.cache, g.shader_dir, *noon);
    if (!probe) return std::unexpected(probe.error());

    ProbeRun run;
    auto zenith = front_zenith(g, *probe);
    if (!zenith) return std::unexpected(zenith.error());
    run.noon_zenith = *zenith;

    const r::IblViewSet before = probe->views();
    auto dusk = lut_sky(*atmos, glm::vec3(0.95F, 0.12F, 0.0F));
    if (!dusk) return std::unexpected(dusk.error());
    for (std::uint32_t i = 0; i < r::DynamicIbl::cycle_step_count(); ++i) {
        rhi::RenderGraph graph;
        if (auto s = probe->add_step_to_graph(graph, *dusk); !s) return std::unexpected(s.error());
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto ran = quat::test::submit_and_wait(g.device,
                                               [&](VkCommandBuffer cmd) { graph.execute(cmd); });
        if (!ran) return std::unexpected(ran.error());
    }
    run.flipped = probe->views().irradiance != before.irradiance;
    zenith = front_zenith(g, *probe);
    if (!zenith) return std::unexpected(zenith.error());
    run.dusk_zenith = *zenith;
    return run;
}

// A moonless night (R22.2.1): the sky is ~2e-8 HDR units, below RGBA16F's
// smallest subnormal. The probe stores radiance * 2^-e with e (alpha) the
// sky-view LUT's exponent, so the night survives the initial bake.
struct NightProbe {
    glm::vec3 zenith{0.0F}; // decoded irradiance, HDR units
    float     exponent = 0.0F;
};

std::expected<NightProbe, Error> night_probe(quat::test::GpuContext& g) {
    namespace ph = r::photometry;
    auto atmos = r::AtmospherePass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!atmos) return std::unexpected(atmos.error());
    r::IblCycleParams p{};
    p.sun_to = glm::normalize(glm::vec3(0.0F, -0.64F, -0.77F)); // -40 deg
    p.clouds.enabled = false;
    r::SkyLights lights;
    lights.night_irradiance = ph::k_night_sky_floor_lux / ph::k_sun_reference_lux;
    if (auto s = atmos->ensure_skyview(p.sun_to, lights); !s) return std::unexpected(s.error());
    p.skyview = atmos->skyview_view();
    p.transmittance = atmos->transmittance_view();
    auto probe = r::DynamicIbl::create(g.device, g.allocator, g.cache, g.shader_dir, p);
    if (!probe) return std::unexpected(probe.error());
    auto irr = quat::test::read_rgba16f(g, probe->front_irradiance_image(), 0, k_up_face,
                                        r::ibl_irradiance_size, r::ibl_irradiance_size);
    if (!irr) return std::unexpected(irr.error());
    const glm::vec4 t = face_centre(*irr, r::ibl_irradiance_size);
    return NightProbe{glm::vec3(t) * std::exp2(t.a), t.a};
}

const std::expected<ProbeRun, Error>& probe_run(quat::test::GpuContext& g) {
    static const std::expected<ProbeRun, Error> run = noon_then_dusk(g);
    return run;
}

} // namespace

// At high NdotV and low roughness the split-sum scale tends to ~1 and the
// bias to ~0.
TEST(GpuIbl, BrdfLutScaleAndBiasAreInRange) {
    QUAT_REQUIRE_GPU(g);
    const auto& maps = baked(*g);
    ASSERT_OK(maps);
    constexpr std::uint32_t n = r::ibl_brdf_lut_size;
    const glm::vec4 texel = maps->brdf_lut[static_cast<std::size_t>(4) * n + (n - 4)];
    EXPECT_GT(texel.x, 0.8F);
    EXPECT_LE(texel.x, 1.05F);
    EXPECT_GE(texel.y, -0.01F);
    EXPECT_LT(texel.y, 0.3F);
}

// Irradiance from the +Y (up) face centre: positive and blue-dominant (the
// sky zenith).
TEST(GpuIbl, ZenithIrradianceIsSkyBlue) {
    QUAT_REQUIRE_GPU(g);
    const auto& maps = baked(*g);
    ASSERT_OK(maps);
    const glm::vec4 c = face_centre(maps->irradiance_up, r::ibl_irradiance_size);
    EXPECT_GT(c.r, 0.0F);
    EXPECT_GT(c.b, 0.0F);
    EXPECT_GT(c.b, c.r);
}

// The prefiltered mip 0 (mirror) +Y face centre is a near-mirror sky sample:
// positive and b >= r (the exact texel may land on a white cloud, b == r).
TEST(GpuIbl, PrefilteredMirrorIsSkyBlue) {
    QUAT_REQUIRE_GPU(g);
    const auto& maps = baked(*g);
    ASSERT_OK(maps);
    const glm::vec4 c = face_centre(maps->prefiltered_up, r::ibl_prefilter_size);
    EXPECT_GT(c.r, 0.0F);
    EXPECT_GE(c.b, c.r);
}

// The initial blocking cycle lands sky-blue zenith irradiance in the front set.
TEST(GpuDynamicIbl, InitialCycleIsSkyBlue) {
    QUAT_REQUIRE_GPU(g);
    const auto& run = probe_run(*g);
    ASSERT_OK(run);
    EXPECT_GT(run->noon_zenith.b, 0.0F);
    EXPECT_GT(run->noon_zenith.b, run->noon_zenith.r);
}

TEST(GpuDynamicIbl, CompletedCycleFlipsTheProbeSets) {
    QUAT_REQUIRE_GPU(g);
    const auto& run = probe_run(*g);
    ASSERT_OK(run);
    EXPECT_TRUE(run->flipped);
}

// Dusk irradiance is finite, and the zenith dims measurably as the sun drops
// to the horizon.
TEST(GpuDynamicIbl, IrradianceFollowsTheSunDown) {
    QUAT_REQUIRE_GPU(g);
    const auto& run = probe_run(*g);
    ASSERT_OK(run);
    EXPECT_GE(run->dusk_zenith.r, 0.0F) << "dusk irradiance is not finite";
    EXPECT_GE(run->dusk_zenith.b, 0.0F) << "dusk irradiance is not finite";
    EXPECT_LE(run->dusk_zenith.b, run->noon_zenith.b * 0.8F);
}

namespace {

// R13.4: the probe bakes the v2 clouds of the layer it is given — an
// overcast deck overhead turns the zenith irradiance from sky blue toward
// cloud white (blue / red closer to 1), and the clear layer leaves it blue.
std::expected<std::array<glm::vec3, 2>, Error> clear_then_overcast(quat::test::GpuContext& g) {
    auto atmos = r::AtmospherePass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!atmos) return std::unexpected(atmos.error());
    auto noise = r::CloudNoisePass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!noise) return std::unexpected(noise.error());
    std::array<glm::vec3, 2> out{};
    for (int i = 0; i < 2; ++i) {
        auto p = lut_sky(*atmos, glm::vec3(0.3F, 1.0F, 0.3F));
        if (!p) return std::unexpected(p.error());
        p->clouds.enabled = true;
        r::CloudSettings c;
        c.coverage = i == 0 ? 0.0F : 1.0F;
        c.cirrus_coverage = 0.0F;
        p->layer = r::make_cloud_layer(c, false, glm::vec3(0.0F), r::CloudLights{.sun_to = p->sun_to});
        p->noise = &*noise;
        auto probe = r::DynamicIbl::create(g.device, g.allocator, g.cache, g.shader_dir, *p);
        if (!probe) return std::unexpected(probe.error());
        auto zenith = front_zenith(g, *probe);
        if (!zenith) return std::unexpected(zenith.error());
        out[static_cast<std::size_t>(i)] = *zenith;
    }
    return out;
}

} // namespace

TEST(GpuDynamicIbl, OvercastCloudsWhitenTheProbe) {
    QUAT_REQUIRE_GPU(g);
    auto z = clear_then_overcast(*g);
    ASSERT_OK(z);
    const glm::vec3 clear = (*z)[0];
    const glm::vec3 overcast = (*z)[1];
    ASSERT_GT(clear.r, 0.0F);
    ASSERT_GT(overcast.r, 0.0F);
    EXPECT_GT(clear.b / clear.r, 1.2F) << "clear: sky blue";
    EXPECT_LT(overcast.b / overcast.r, 0.85F * (clear.b / clear.r)) << "overcast: whiter";
}

// The night sky survives the probe: stored near 1 with a large negative
// exponent, and decoded to the order of the dome's luminance (E / pi in lux
// -> HDR units; the irradiance map holds cosine-weighted averages of it).
TEST(GpuDynamicIbl, NightSkyKeepsItsPrecision) {
    QUAT_REQUIRE_GPU(g);
    namespace ph = r::photometry;
    auto night = night_probe(*g);
    ASSERT_OK(night);
    EXPECT_LT(night->exponent, -20.0F) << "the night was not normalised";
    const float dome = ph::k_night_sky_floor_lux / 3.14159265F / ph::k_nits_per_unit;
    const float zenith = glm::dot(night->zenith, glm::vec3(0.2126F, 0.7152F, 0.0722F));
    EXPECT_GT(zenith, dome * 0.3F);
    EXPECT_LT(zenith, dome * 4.0F);
}

// #673: the cycle's convolution is cut into slices (ibl_schedule.hpp). Run one
// step per frame as at runtime, the front set (what lighting samples) must not
// change until the cycle completes (no half-updated map is ever visible), and
// the completed set must be the whole of what one blocking bake of the same
// sky gives: a slice that missed a face would leave the old sun's light there.
TEST(GpuDynamicIbl, SlicedStepsNeverShowAHalfUpdatedMapAndCompleteTheWholeSet) {
    QUAT_REQUIRE_GPU(g);
    auto atmos = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(atmos);
    // The start is 0.8 degrees of sun elevation from the target: under k_ibl_jump_sun_degrees, so
    // the probe takes the sliced path (a bigger move is a jump and bakes whole: the next test).
    const glm::vec3 dusk_dir = glm::normalize(glm::vec3(0.95F, 0.12F, 0.0F));
    const float start_elev = std::asin(dusk_dir.y) + glm::radians(0.8F);
    const glm::vec3 noon_dir(std::cos(start_elev), std::sin(start_elev), 0.0F);

    // The reference: a blocking bake of the dusk sky with no slicing.
    auto dusk = lut_sky(*atmos, dusk_dir);
    ASSERT_OK(dusk);
    // Unsliced: the env cube in one step, one dispatch for the irradiance and one a mip, with no
    // face offsets, so it is independent of the slicing and the block interleave under test.
    auto reference = r::DynamicIbl::create(
        g->device, g->allocator, g->cache, g->shader_dir, *dusk,
        r::IblCycleShape{.slice_samples = std::numeric_limits<std::uint64_t>::max(),
                         .env_phases = 1});
    ASSERT_OK(reference);

    using Maps = std::vector<std::vector<glm::vec4>>; // irradiance faces, then every (mip, face)
    const auto read_maps = [&](const r::DynamicIbl& p) -> std::expected<Maps, Error> {
        Maps out;
        for (std::uint32_t face = 0; face < 6; ++face) {
            auto irr = quat::test::read_rgba16f(*g, p.front_irradiance_image(), 0, face,
                                                r::ibl_irradiance_size, r::ibl_irradiance_size);
            if (!irr) return std::unexpected(irr.error());
            out.push_back(std::move(*irr));
        }
        for (std::uint32_t mip = 0; mip < r::prefilter_mip_count; ++mip) {
            for (std::uint32_t face = 0; face < 6; ++face) {
                const std::uint32_t size = r::ibl_prefilter_size >> mip;
                auto pre = quat::test::read_rgba16f(*g, p.front_prefiltered_image(), mip, face,
                                                    size, size);
                if (!pre) return std::unexpected(pre.error());
                out.push_back(std::move(*pre));
            }
        }
        return out;
    };
    auto want = read_maps(*reference);
    ASSERT_OK(want);

    // The probe under test starts at noon and steps to dusk a frame at a time.
    auto noon = lut_sky(*atmos, noon_dir);
    ASSERT_OK(noon);
    auto probe = r::DynamicIbl::create(g->device, g->allocator, g->cache, g->shader_dir, *noon);
    ASSERT_OK(probe);
    auto before = read_maps(*probe);
    ASSERT_OK(before);
    ASSERT_NE(*before, *want) << "noon and dusk must differ for the check to mean anything";
    auto sky = lut_sky(*atmos, dusk_dir);
    ASSERT_OK(sky);
    const std::uint32_t steps = probe->steps_in_cycle();
    ASSERT_GT(steps, reference->steps_in_cycle()) << "the probe is sliced, the reference is not";
    for (std::uint32_t i = 0; i < steps; ++i) {
        rhi::RenderGraph graph;
        ASSERT_OK(probe->add_step_to_graph(graph, *sky));
        ASSERT_OK(graph.compile());
        ASSERT_OK(quat::test::submit_and_wait(g->device,
                                              [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
        auto now = read_maps(*probe);
        ASSERT_OK(now);
        if (i + 1 < steps) {
            EXPECT_EQ(*now, *before) << "the front set changed at step " << i << " of " << steps;
        } else {
            EXPECT_EQ(*now, *want) << "the completed set is not the whole dusk bake";
        }
    }
}

// #673: a scene whose sky is set at load (weather, season) or snaps must not
// show the old sky until a sliced cycle completes: the frame that sees the
// jump bakes the whole probe, so its lookups equal a probe created with the
// new sky. A smooth change keeps the sliced cycle (the front set stays).
TEST(GpuDynamicIbl, ASkyThatJumpsIsBakedWholeOnTheFrameThatSeesItAndASmoothOneIsNot) {
    QUAT_REQUIRE_GPU(g);
    auto atmos = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(atmos);
    auto noise = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(noise);
    const auto params = [&](float coverage, const glm::vec3& sun) {
        auto p = lut_sky(*atmos, sun);
        p->clouds.enabled = true;
        r::CloudSettings c;
        c.coverage = coverage;
        p->layer = r::make_cloud_layer(c, false, glm::vec3(0.0F), r::CloudLights{.sun_to = p->sun_to});
        p->noise = &*noise;
        return *p;
    };
    using Maps = std::vector<std::vector<glm::vec4>>;
    const auto read_maps = [&](const r::DynamicIbl& p) -> std::expected<Maps, Error> {
        Maps out;
        for (std::uint32_t face = 0; face < 6; ++face) {
            auto irr = quat::test::read_rgba16f(*g, p.front_irradiance_image(), 0, face,
                                                r::ibl_irradiance_size, r::ibl_irradiance_size);
            if (!irr) return std::unexpected(irr.error());
            out.push_back(std::move(*irr));
        }
        for (std::uint32_t mip = 0; mip < r::prefilter_mip_count; ++mip) {
            for (std::uint32_t face = 0; face < 6; ++face) {
                const std::uint32_t size = r::ibl_prefilter_size >> mip;
                auto pre = quat::test::read_rgba16f(*g, p.front_prefiltered_image(), mip, face,
                                                    size, size);
                if (!pre) return std::unexpected(pre.error());
                out.push_back(std::move(*pre));
            }
        }
        return out;
    };
    const glm::vec3 noon(0.3F, 1.0F, 0.3F);
    const auto run_frame = [&](r::DynamicIbl& probe, const r::IblCycleParams& p) {
        rhi::RenderGraph graph;
        ASSERT_OK(probe.add_step_to_graph(graph, p));
        ASSERT_OK(graph.compile());
        ASSERT_OK(quat::test::submit_and_wait(g->device,
                                              [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
    };

    // The reference: a probe created with the overcast sky.
    const r::IblCycleParams overcast = params(1.0F, noon);
    auto reference = r::DynamicIbl::create(g->device, g->allocator, g->cache, g->shader_dir, overcast);
    ASSERT_OK(reference);
    auto want = read_maps(*reference);
    ASSERT_OK(want);

    // The probe starts with the clear sky (what the renderer creates it with)
    // and the scene's overcast sky arrives on its first frame.
    const r::IblCycleParams clear = params(0.0F, noon);
    auto probe = r::DynamicIbl::create(g->device, g->allocator, g->cache, g->shader_dir, clear);
    ASSERT_OK(probe);
    auto before = read_maps(*probe);
    ASSERT_OK(before);
    ASSERT_NE(*before, *want) << "clear and overcast must differ for the check to mean anything";
    run_frame(*probe, overcast);
    auto first = read_maps(*probe);
    ASSERT_OK(first);
    EXPECT_EQ(*first, *want) << "the first frame after the jump does not light with the new sky";

    // A smooth change (the sun a fraction of a degree) refreshes sliced: the
    // front set does not move on that frame.
    r::IblCycleParams drift = overcast;
    drift.sun_to = glm::normalize(overcast.sun_to + glm::vec3(0.01F, 0.0F, 0.0F));
    run_frame(*probe, drift);
    auto after = read_maps(*probe);
    ASSERT_OK(after);
    EXPECT_EQ(*after, *first) << "a smooth change must not rebuild the whole probe";

    // A jump while a sliced cycle is under way abandons it: the next frame is whole.
    run_frame(*probe, drift); // a few sliced steps of the drift cycle
    run_frame(*probe, drift);
    run_frame(*probe, clear);
    auto back = read_maps(*probe);
    ASSERT_OK(back);
    EXPECT_EQ(*back, *before) << "a jump mid-cycle does not rebuild the whole probe";
}

// #673: a jump abandons a sliced cycle whose back maps are open (GENERAL) in
// the convolution: the whole bake must put them back to their sampling layout
// first (validation would flag a wrong layout) and then overwrite every texel.
// The cycle is stepped past the 24 environment steps, once into the
// irradiance slices and once into the prefilter slices, then the sky jumps.
TEST(GpuDynamicIbl, AJumpInTheMiddleOfTheConvolutionStillBakesTheWholeSky) {
    QUAT_REQUIRE_GPU(g);
    auto atmos = r::AtmospherePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(atmos);
    auto noise = r::CloudNoisePass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(noise);
    const glm::vec3 noon(0.3F, 1.0F, 0.3F);
    const auto params = [&](float coverage) {
        auto p = lut_sky(*atmos, noon);
        p->clouds.enabled = true;
        r::CloudSettings c;
        c.coverage = coverage;
        p->layer = r::make_cloud_layer(c, false, glm::vec3(0.0F), r::CloudLights{.sun_to = p->sun_to});
        p->noise = &*noise;
        return *p;
    };
    using Maps = std::vector<std::vector<glm::vec4>>;
    const auto read_maps = [&](const r::DynamicIbl& p) -> std::expected<Maps, Error> {
        Maps out;
        for (std::uint32_t face = 0; face < 6; ++face) {
            auto irr = quat::test::read_rgba16f(*g, p.front_irradiance_image(), 0, face,
                                                r::ibl_irradiance_size, r::ibl_irradiance_size);
            if (!irr) return std::unexpected(irr.error());
            out.push_back(std::move(*irr));
        }
        for (std::uint32_t mip = 0; mip < r::prefilter_mip_count; ++mip) {
            for (std::uint32_t face = 0; face < 6; ++face) {
                const std::uint32_t size = r::ibl_prefilter_size >> mip;
                auto pre = quat::test::read_rgba16f(*g, p.front_prefiltered_image(), mip, face,
                                                    size, size);
                if (!pre) return std::unexpected(pre.error());
                out.push_back(std::move(*pre));
            }
        }
        return out;
    };
    const auto run_frame = [&](r::DynamicIbl& probe, const r::IblCycleParams& p) {
        rhi::RenderGraph graph;
        ASSERT_OK(probe.add_step_to_graph(graph, p));
        ASSERT_OK(graph.compile());
        ASSERT_OK(quat::test::submit_and_wait(g->device,
                                              [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
    };

    const r::IblCycleParams overcast = params(1.0F);
    auto reference = r::DynamicIbl::create(g->device, g->allocator, g->cache, g->shader_dir, overcast);
    ASSERT_OK(reference);
    auto want = read_maps(*reference);
    ASSERT_OK(want);

    const r::IblCycleParams clear = params(0.0F);
    r::IblCycleParams drift = clear; // a sub-threshold sun move: starts a sliced cycle
    drift.sun_to = glm::normalize(clear.sun_to + glm::vec3(0.01F, 0.0F, 0.0F));

    const auto schedule = r::ibl_convolution_schedule();
    std::uint32_t first_prefilter = 0;
    while (first_prefilter < schedule.size() &&
           schedule[first_prefilter].kind != r::IblConvKind::prefilter) {
        ++first_prefilter;
    }
    ASSERT_GT(first_prefilter, 2U);
    ASSERT_LT(first_prefilter + 1, schedule.size());
    const std::uint32_t env = r::k_ibl_env_phases;
    // Steps executed before the jump: two irradiance slices done (the map is
    // open, more to come); the first prefilter slice done (that map is open).
    const std::uint32_t cases[] = {env + 2, env + first_prefilter + 1};
    for (const std::uint32_t executed : cases) {
        SCOPED_TRACE("steps before the jump: " + std::to_string(executed));
        auto probe = r::DynamicIbl::create(g->device, g->allocator, g->cache, g->shader_dir, clear);
        ASSERT_OK(probe);
        auto before = read_maps(*probe);
        ASSERT_OK(before);
        ASSERT_NE(*before, *want) << "clear and overcast must differ for the check to mean anything";
        for (std::uint32_t i = 0; i < executed; ++i) run_frame(*probe, drift);
        auto mid = read_maps(*probe);
        ASSERT_OK(mid);
        ASSERT_EQ(*mid, *before) << "the front set must not move before the cycle completes";
        // The case reached the convolution: a back map is open (GENERAL). Lavapipe does not
        // enforce image layouts, so what the jump must do is observable here: close it.
        ASSERT_TRUE(probe->convolution_open());
        run_frame(*probe, overcast);
        EXPECT_FALSE(probe->convolution_open()) << "the whole bake left a map open";
        auto got = read_maps(*probe);
        ASSERT_OK(got);
        EXPECT_EQ(*got, *want) << "the jump did not bake the whole overcast sky";
    }
}
