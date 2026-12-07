// GPU precipitation (R13.2): the simulation against its CPU reference, the
// rain-occlusion map keeping a roof's footprint dry (a mesh roof, and a
// terrain tile drawn with its CDLOD casters), and the draw pass.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/precipitation_pass.hpp"
#include "engine/renderer/rain_occlusion_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/heightmap.hpp"
#include "engine/weather/lightning.hpp"
#include "engine/weather/precipitation.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace w = engine::weather;
using engine::core::Error;

constexpr VkExtent2D kExtent{96, 64};

[[nodiscard]] r::PrecipitationFrame rain_frame(float dt, float intensity) {
    r::PrecipitationFrame f;
    f.camera = {0.0F, 1.7F, 0.0F};
    f.camera_forward = {0.0F, 0.0F, -1.0F};
    f.view = glm::lookAt(f.camera, glm::vec3(0.0F, 1.2F, -10.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    f.proj = glm::perspective(glm::radians(60.0F), 1.5F, 0.1F, 500.0F);
    f.proj[1][1] *= -1.0F;
    f.extent = kExtent;
    f.dt = dt;
    f.time_s = 3.0;
    f.intensity = intensity;
    f.snow_share = 0.0F;
    f.temperature_c = 12.0F;
    f.wind_mean = {2.0F, 0.0F, 1.0F};
    f.occlusion = w::rain_occlusion_frame(f.camera, {0.0F, -1.0F, 0.0F});
    f.sun.direction = glm::vec4(glm::normalize(glm::vec3(0.3F, 0.8F, 0.2F)), 0.0F);
    f.sun.color = glm::vec4(1.0F, 1.0F, 1.0F, 3.0F);
    return f;
}

// Runs `declare` in one graph and reads the particle buffer back.
template <typename Declare>
[[nodiscard]] std::expected<std::vector<w::PrecipitationParticle>, Error>
run(quat::test::GpuContext& g, Declare&& declare) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto out = declare(graph);
    if (!out) return std::unexpected(out.error());
    constexpr VkDeviceSize bytes =
        VkDeviceSize{w::k_precipitation_capacity} * sizeof(w::PrecipitationParticle);
    auto host = quat::test::host_readback_buffer(g.allocator, bytes);
    if (!host) return std::unexpected(host.error());
    const VkBuffer dst = host->handle();
    const rhi::ResourceHandle src = out->particles;
    (void)graph.add_pass("readback", rhi::PassType::transfer)
        .reads(src, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            const VkBufferCopy copy{0, 0, bytes};
            vkCmdCopyBuffer(ctx.cmd(), ctx.resolve(src).buffer, dst, 1, &copy);
        });
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
    if (!done) return std::unexpected(done.error());
    (void)host->invalidate_mapped();
    std::vector<w::PrecipitationParticle> ps(w::k_precipitation_capacity);
    std::memcpy(ps.data(), host->mapped(), bytes);
    return ps;
}

TEST(GpuPrecipitation, SimulationMatchesTheCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    // Fill, then three steps of sleet in the mean wind.
    std::vector<w::PrecipitationParticle> gpu;
    for (int frame = 0; frame < 4; ++frame) {
        r::PrecipitationFrame f = rain_frame(frame == 0 ? 0.0F : 1.0F / 30.0F, 1.0F);
        f.snow_share = 0.4F;
        f.temperature_c = 1.0F;
        f.reset = frame == 0;
        auto ps = run(*g, [&](rhi::RenderGraph& graph) {
            return pass->add_to_graph(graph, 0, f, r::PrecipitationTargets{});
        });
        ASSERT_OK(ps);
        gpu = std::move(*ps);
    }
    std::size_t compared = 0;
    std::size_t mismatched = 0;
    float worst = 0.0F;
    for (std::uint32_t layer = 0; layer < 2; ++layer) {
        r::PrecipitationFrame f = rain_frame(0.0F, 1.0F);
        f.snow_share = 0.4F;
        f.temperature_c = 1.0F;
        const std::uint32_t base = layer == 0 ? 0U : w::k_near_layer.capacity;
        const std::uint32_t count = layer == 0 ? w::k_near_layer.capacity : w::k_mid_layer.capacity;
        w::PrecipitationStepParams prm = r::precipitation_step_params(f, layer);
        for (std::uint32_t i = 0; i < count; i += 7) {
            w::PrecipitationParticle cpu = w::respawn_particle(prm, i, 0, true);
            for (int step = 1; step < 4; ++step) {
                r::PrecipitationFrame fs = f;
                fs.dt = 1.0F / 30.0F;
                const w::PrecipitationStepParams sp = r::precipitation_step_params(fs, layer);
                w::precipitation_step(cpu, i, sp, f.wind_mean, nullptr);
            }
            const w::PrecipitationParticle& p = gpu[base + i];
            ++compared;
            if (p.state != cpu.state) {
                ++mismatched; // a respawn decided the other way at the boundary
                continue;
            }
            worst = std::max(worst, glm::length(p.position - cpu.position));
            EXPECT_NEAR(p.diameter_mm, cpu.diameter_mm, 1e-3F * cpu.diameter_mm + 1e-4F);
        }
    }
    EXPECT_GT(compared, 7000U);
    EXPECT_LT(mismatched, compared / 200) << "particles whose respawn differed";
    EXPECT_LT(worst, 2e-3F) << "metres";
}

TEST(GpuPrecipitation, PausedFramesDoNotMoveParticles) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    std::vector<std::vector<w::PrecipitationParticle>> snaps;
    for (float dt : {0.0F, 0.0F}) {
        r::PrecipitationFrame f = rain_frame(dt, 1.0F);
        auto ps = run(*g, [&](rhi::RenderGraph& graph) {
            return pass->add_to_graph(graph, 0, f, r::PrecipitationTargets{});
        });
        ASSERT_OK(ps);
        snaps.push_back(std::move(*ps));
    }
    EXPECT_EQ(std::memcmp(snaps[0].data(), snaps[1].data(),
                          snaps[0].size() * sizeof(w::PrecipitationParticle)),
              0);
}

// A 6 x 0.3 x 6 m box (a roof) centred above the camera, top at y = 3.
[[nodiscard]] std::vector<engine::asset::Vertex> box_vertices(glm::vec3 lo, glm::vec3 hi,
                                                              std::vector<std::uint32_t>& indices) {
    std::vector<engine::asset::Vertex> v(8);
    for (int i = 0; i < 8; ++i) {
        v[static_cast<std::size_t>(i)].position = {(i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y,
                                                   (i & 4) ? hi.z : lo.z};
    }
    indices = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1,
               2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
    return v;
}

TEST(GpuPrecipitation, NothingFallsUnderTheRoof) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    auto occlusion = r::RainOcclusionPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(occlusion);
    std::vector<std::uint32_t> indices;
    const auto verts = box_vertices({-3.0F, 2.7F, -3.0F}, {3.0F, 3.0F, 3.0F}, indices);
    auto roof = quat::test::upload_mesh(*g, verts, indices);
    ASSERT_OK(roof);
    r::InstancedDrawList casters;
    casters.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    r::InstancedDraw d;
    d.mesh = &*roof;
    d.instance_count = 1;
    casters.draws.push_back(d);

    std::vector<w::PrecipitationParticle> ps;
    for (int frame = 0; frame < 90; ++frame) {
        r::PrecipitationFrame f = rain_frame(frame == 0 ? 0.0F : 1.0F / 20.0F, 1.0F);
        f.wind_mean = glm::vec3(0.0F);
        auto out = run(*g, [&](rhi::RenderGraph& graph) -> std::expected<r::PrecipitationOutput, Error> {
            auto map = occlusion->add_to_graph(graph, 0, f.occlusion, casters);
            if (!map) return std::unexpected(map.error());
            r::PrecipitationTargets t;
            t.occlusion = map->depth;
            return pass->add_to_graph(graph, 0, f, t);
        });
        ASSERT_OK(out);
        ps = std::move(*out);
    }
    int under = 0;
    int beside = 0;
    for (std::uint32_t i = 0; i < w::k_near_layer.capacity; ++i) {
        const glm::vec3 p = ps[i].position;
        if (std::abs(p.x) < 2.8F && std::abs(p.z) < 2.8F && p.y < 2.7F) ++under; // the underside
        if (std::abs(p.x) > 4.0F && std::abs(p.x) < 10.0F && std::abs(p.z) < 2.8F && p.y < 2.7F) ++beside;
    }
    EXPECT_EQ(under, 0) << "drops below the roof";
    // The same footprint area beside the roof (2 x 6 x 5.6 m) at the box's
    // density (32768 / 28 x 18 x 28 m^3 ~ 2.3 /m^3) over the ~11.6 m below
    // 2.7 m: thousands.
    EXPECT_GT(beside, 300);
}

// R27.2: the terrain draws into the rain-occlusion map with its CDLOD shadow
// casters (the selection terrain_lod_select wrote this frame, declared as the
// map pass's graph reads). A flat 32 m tile 3 m above the camera is a roof:
// with its casters no drop falls under it in front of the camera; without
// them the same volume fills with rain. (The casters are the sun-shadow
// selection, culled against the cascades' caster volume, which holds the
// on-screen part of the map: the count stays in front of the camera.)
TEST(GpuPrecipitation, NothingFallsUnderATerrainRoof) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    auto occlusion = r::RainOcclusionPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(occlusion);
    auto mesh = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh);
    auto terrain = r::TerrainPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(terrain);
    engine::terrain::Heightmap roof;
    roof.resolution = 65;
    roof.tile_size_m = 32.0F;
    roof.heights.assign(std::size_t{65} * 65, 0.0F);
    const glm::vec3 anchor(0.0F, 3.0F, 0.0F); // the tile's surface, centred on the camera
    ASSERT_OK(terrain->set_tile({0, 0}, roof, g->transfer));
    terrain->tick(1.0F / 60.0F);

    const auto under_roof = [&](bool with_terrain) -> std::expected<int, Error> {
        std::vector<w::PrecipitationParticle> ps;
        for (int frame = 0; frame < 90; ++frame) {
            r::PrecipitationFrame f = rain_frame(frame == 0 ? 0.0F : 1.0F / 20.0F, 1.0F);
            f.wind_mean = glm::vec3(0.0F);
            const glm::mat4 view_proj = f.proj * f.view;
            r::CsmSettings csm;
            csm.gpu_depth_bounds = false;
            csm.max_distance = 60.0F;
            const r::CsmView view{f.view, f.proj, glm::normalize(glm::vec3(0.1F, 1.0F, 0.1F))};
            const glm::mat4 cull = r::caster_cull_view_proj(view, csm, r::shadow_map_size);
            auto out = run(*g, [&](rhi::RenderGraph& graph) -> std::expected<r::PrecipitationOutput, Error> {
                const std::vector<r::DrawItem> none;
                auto gbuffer = mesh->add_to_graph(graph, kExtent, view_proj, none);
                if (!gbuffer) return std::unexpected(gbuffer.error());
                terrain->add_to_graph(graph, *gbuffer, kExtent, view_proj, f.camera, anchor,
                                      1000.0F, glm::radians(60.0F), &cull);
                std::vector<r::ShadowCaster> extra;
                if (with_terrain) {
                    extra.push_back(terrain->shadow_casters(cull, f.camera, anchor));
                    if (!extra.back()) return std::unexpected(Error{"terrain produced no casters"});
                }
                auto map = occlusion->add_to_graph(graph, 0, f.occlusion, r::InstancedDrawList{}, extra);
                if (!map) return std::unexpected(map.error());
                r::PrecipitationTargets t;
                t.occlusion = map->depth;
                return pass->add_to_graph(graph, 0, f, t);
            });
            if (!out) return std::unexpected(out.error());
            ps = std::move(*out);
            terrain->tick(1.0F / 20.0F);
        }
        int under = 0;
        for (std::uint32_t i = 0; i < w::k_near_layer.capacity; ++i) {
            const glm::vec3 p = ps[i].position;
            if (std::abs(p.x) < 12.0F && p.z < -2.0F && p.z > -12.0F && p.y < 2.8F) ++under;
        }
        return under;
    };
    const auto with = under_roof(true);
    ASSERT_OK(with);
    const auto without = under_roof(false);
    ASSERT_OK(without);
    EXPECT_EQ(*with, 0) << "drops below the terrain roof";
    // 24 x 10 m under the roof down to the layer's floor, ~2.3 drops / m^3.
    EXPECT_GT(*without, 300) << "the control: without the terrain the volume fills";
}

// The draw pass at kExtent over a cleared (black) HDR and a depth buffer
// cleared to `scene_depth` (1 = sky; 0.99 = a wall ~10 m away, nearer than
// the haze starts), with `bolt` drawn at full flash when given; reads back
// the HDR (RGBA16F) or, with `reactive`, the reactive mask (R8).
[[nodiscard]] std::expected<quat::test::HostImage, Error>
render_precipitation(quat::test::GpuContext& g, r::PrecipitationPass& pass, float intensity,
                     std::span<const w::BoltSegment> bolt, bool reactive,
                     float scene_depth = 1.0F, float pre_exposure = 1.0F, bool far_layer = false,
                     float snow_share = 0.0F, float sun_intensity = 3.0F) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    const rhi::ResourceHandle hdr = graph.create_transient_image(
        "hdr", r::hdr_color_format, kExtent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const rhi::ResourceHandle depth = graph.create_transient_image(
        "depth", r::gbuffer_depth_format, kExtent,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass("clear", rhi::PassType::transfer)
        .writes(hdr, rhi::ResourceUsage::transfer_dst)
        .writes(depth, rhi::ResourceUsage::transfer_dst)
        .execute([=](rhi::PassContext& ctx) {
            const VkClearColorValue black{};
            const VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(hdr).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &cr);
            const VkClearDepthStencilValue far{scene_depth, 0};
            const VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
            vkCmdClearDepthStencilImage(ctx.cmd(), ctx.resolve(depth).image,
                                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &far, 1, &dr);
        });
    r::PrecipitationFrame f = rain_frame(0.0F, intensity);
    f.far_layer = far_layer;
    f.snow_share = snow_share;
    f.temperature_c = snow_share > 0.5F ? -5.0F : 12.0F;
    f.sun.color.w = sun_intensity;
    f.bolt = bolt;
    f.bolt_flash = bolt.empty() ? 0.0F : 1.0F;
    f.pre_exposure = pre_exposure;
    r::PrecipitationTargets t;
    t.hdr = hdr;
    t.depth = depth;
    auto out = pass.add_to_graph(graph, 0, f, t);
    if (!out) return std::unexpected(out.error());
    if (reactive) {
        if (!out->reactive.valid()) return std::unexpected(Error{"no reactive mask"});
        return quat::test::render_to_host(g, graph, out->reactive, kExtent, 1);
    }
    return quat::test::render_to_host(g, graph, hdr, kExtent, 8);
}

[[nodiscard]] float brightness(const glm::vec4& c) { return c.r + c.g + c.b; }

TEST(GpuPrecipitation, DrawsLitStreaksIntoTheHdr) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    auto dry = render_precipitation(*g, *pass, 0.0F, {}, false);
    ASSERT_OK(dry);
    auto wet = render_precipitation(*g, *pass, 1.0F, {}, false);
    ASSERT_OK(wet);
    int lit_dry = 0;
    int lit_wet = 0;
    float brightest = 0.0F;
    for (std::uint32_t y = 0; y < kExtent.height; ++y) {
        for (std::uint32_t x = 0; x < kExtent.width; ++x) {
            const glm::vec4 b = wet->rgba16f(x, y);
            ASSERT_TRUE(std::isfinite(b.r) && std::isfinite(b.g) && std::isfinite(b.b));
            lit_dry += brightness(dry->rgba16f(x, y)) > 1e-4F;
            lit_wet += brightness(b) > 1e-4F;
            brightest = std::max(brightest, brightness(b));
        }
    }
    EXPECT_EQ(lit_dry, 0) << "no precipitation draws nothing";
    EXPECT_GT(lit_wet, static_cast<int>(kExtent.width * kExtent.height / 20));
    EXPECT_GT(brightest, 0.01F);
}

// #669: falling snow is a scatter of small lit dots, not a white veil: no
// flake is bigger than a few pixels (the draw clamps them to 6 px, and the
// layer is thin enough that dots rarely touch), the flakes are lit (they
// brighten with the sun: not a constant colour), and the far haze stays
// transparent. The near fade (transparent inside 0.3 m) is pinned by
// SnowFlake.IsTransparentInsideThirtyCentimetresAndOpaqueBeyondOneAndAHalf: the
// pass cannot place a particle, and its draw uses that function's constants.
TEST(GpuPrecipitation, SnowFlakesAreSmallLitDotsNotAVeil) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    auto sunlit = render_precipitation(*g, *pass, 1.0F, {}, false, 0.99F, 1.0F, false, 1.0F, 3.0F);
    ASSERT_OK(sunlit);
    auto shaded = render_precipitation(*g, *pass, 1.0F, {}, false, 0.99F, 1.0F, false, 1.0F, 0.0F);
    ASSERT_OK(shaded);
    const std::uint32_t w_px = kExtent.width;
    const std::uint32_t h_px = kExtent.height;
    std::vector<int> label(static_cast<std::size_t>(w_px) * h_px, -1);
    const auto at = [&](std::uint32_t x, std::uint32_t y) -> int& { return label[y * w_px + x]; };
    // The haze ramps in faintly in front of a wall 10 m away (about 0.004);
    // a flake's pixels are far above it.
    constexpr float k_lit = 0.02F;
    std::vector<int> sides; // the larger side of each blob's bounding box
    int lit_px = 0;
    double sum_sun = 0.0;
    double sum_shade = 0.0;
    for (std::uint32_t y = 0; y < h_px; ++y) {
        for (std::uint32_t x = 0; x < w_px; ++x) {
            const glm::vec4 c = sunlit->rgba16f(x, y);
            ASSERT_TRUE(std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b));
            if (brightness(c) <= k_lit || at(x, y) >= 0) continue;
            // Flood fill (4-connected) over lit pixels.
            std::vector<std::pair<std::uint32_t, std::uint32_t>> stack{{x, y}};
            const int id = static_cast<int>(sides.size());
            at(x, y) = id;
            std::uint32_t x0 = x, x1 = x, y0 = y, y1 = y;
            while (!stack.empty()) {
                const auto [cx, cy] = stack.back();
                stack.pop_back();
                x0 = std::min(x0, cx); x1 = std::max(x1, cx);
                y0 = std::min(y0, cy); y1 = std::max(y1, cy);
                ++lit_px;
                sum_sun += brightness(sunlit->rgba16f(cx, cy));
                sum_shade += brightness(shaded->rgba16f(cx, cy));
                const int dx[4] = {1, -1, 0, 0};
                const int dy[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; ++k) {
                    const auto nx = static_cast<std::int64_t>(cx) + dx[k];
                    const auto ny = static_cast<std::int64_t>(cy) + dy[k];
                    if (nx < 0 || ny < 0 || nx >= w_px || ny >= h_px) continue;
                    const auto ux = static_cast<std::uint32_t>(nx);
                    const auto uy = static_cast<std::uint32_t>(ny);
                    if (at(ux, uy) >= 0 || brightness(sunlit->rgba16f(ux, uy)) <= k_lit) continue;
                    at(ux, uy) = id;
                    stack.emplace_back(ux, uy);
                }
            }
            sides.push_back(static_cast<int>(std::max(x1 - x0, y1 - y0)) + 1);
        }
    }
    ASSERT_GT(sides.size(), 5U) << "snow draws flakes";
    std::sort(sides.begin(), sides.end());
    const int median = sides[sides.size() / 2];
    const int p95 = sides[sides.size() * 95 / 100];
    RecordProperty("flakes", std::to_string(sides.size()));
    RecordProperty("median_side_px", std::to_string(median));
    RecordProperty("p95_side_px", std::to_string(p95));
    EXPECT_LE(median, 6) << "a typical flake is a dot";
    EXPECT_LE(p95, 10) << "even a near flake is only a few pixels (clamped to 6 px)";
    // This 96x64 frame is tiny, so a 6 px flake cap is large: master lit 47 % of
    // it (unclamped flakes), this draws about 28 %.
    EXPECT_LT(lit_px, static_cast<int>(w_px * h_px) / 3) << "not a veil over the frame";
    float haze = 1e9F; // the dimmest pixel is the haze floor between flakes
    for (std::uint32_t y = 0; y < h_px; ++y) {
        for (std::uint32_t x = 0; x < w_px; ++x) haze = std::min(haze, brightness(sunlit->rgba16f(x, y)));
    }
    EXPECT_LT(haze, 0.01F) << "the haze between flakes is a faint trace, not a milky veil";
    EXPECT_GT(sum_sun, 1.2 * sum_shade) << "flakes are lit by the sun, not a constant colour";
    EXPECT_GT(sum_shade, 0.0) << "and by the sky";
}

TEST(GpuPrecipitation, MarksItsPixelsReactiveForTaa) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    // In front of a wall ~10 m away (no haze that near).
    auto hdr = render_precipitation(*g, *pass, 1.0F, {}, false, 0.99F);
    ASSERT_OK(hdr);
    auto mask = render_precipitation(*g, *pass, 1.0F, {}, true, 0.99F);
    ASSERT_OK(mask);
    int marked = 0;
    double marked_sum = 0.0;
    double unmarked_sum = 0.0;
    for (std::uint32_t y = 0; y < kExtent.height; ++y) {
        for (std::uint32_t x = 0; x < kExtent.width; ++x) {
            const float v = brightness(hdr->rgba16f(x, y));
            if (*mask->at(x, y) > 0) {
                ++marked;
                marked_sum += v;
            } else {
                unmarked_sum += v;
            }
        }
    }
    const int total = static_cast<int>(kExtent.width * kExtent.height);
    ASSERT_GT(marked, total / 10) << "streak pixels carry a reactive value";
    if (marked < total) {
        EXPECT_GT(marked_sum / marked, unmarked_sum / (total - marked))
            << "the marked pixels are the drawn streaks";
    }
}

// A strike 1.2 km ahead of the camera (rain_frame looks down -Z).
[[nodiscard]] std::vector<w::BoltSegment> test_bolt() {
    const w::LightningStrike strike = w::make_strike(3, 0, 0.0, {0.0F, 1.7F, 0.0F}, 0.0F, 1200.0F,
                                                     glm::vec2(0.0F, -1.0F));
    return w::build_bolt(strike);
}

[[nodiscard]] float brightest_pixel(const quat::test::HostImage& img) {
    float brightest = 0.0F;
    for (std::uint32_t y = 0; y < kExtent.height; ++y) {
        for (std::uint32_t x = 0; x < kExtent.width; ++x) {
            brightest = std::max(brightest, brightness(img.rgba16f(x, y)));
        }
    }
    return brightest;
}

TEST(GpuPrecipitation, DrawsTheLightningBolt) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    std::vector<w::BoltSegment> bolt = test_bolt();
    ASSERT_FALSE(bolt.empty());
    auto img = render_precipitation(*g, *pass, 0.0F, bolt, false);
    ASSERT_OK(img);
    float brightest = 0.0F;
    int glowing = 0;
    for (std::uint32_t y = 0; y < kExtent.height; ++y) {
        for (std::uint32_t x = 0; x < kExtent.width; ++x) {
            const float v = brightness(img->rgba16f(x, y));
            ASSERT_TRUE(std::isfinite(v));
            brightest = std::max(brightest, v);
            glowing += v > 1.0F;
        }
    }
    EXPECT_GT(brightest, 10.0F) << "an emissive channel, far brighter than the sky";
    EXPECT_GT(glowing, 3);
}

// In clear air the bolt's light is in its channel, a line about a pixel wide:
// no wide glow around it (which blooms into a white column).
TEST(GpuPrecipitation, TheBoltIsAThinChannelInClearAir) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    // One straight vertical channel 1.2 km ahead (a branched bolt puts other
    // channels within a few pixels).
    const std::vector<w::BoltSegment> bolt{{.a = {0.0F, 600.0F, -1200.0F},
                                            .b = {0.0F, 0.0F, -1200.0F},
                                            .width_m = 2.0F}};
    auto img = render_precipitation(*g, *pass, 0.0F, bolt, false);
    ASSERT_OK(img);
    int rows = 0;
    double core = 0.0; // within a pixel of each row's peak
    double wide = 0.0; // 3 to 8 pixels from it
    for (std::uint32_t y = 0; y < kExtent.height; ++y) {
        int peak_x = 0;
        float peak = 0.0F;
        for (std::uint32_t x = 0; x < kExtent.width; ++x) {
            const float v = brightness(img->rgba16f(x, y));
            if (v > peak) {
                peak = v;
                peak_x = static_cast<int>(x);
            }
        }
        if (peak < 10.0F) continue;
        ++rows;
        for (int dx = -8; dx <= 8; ++dx) {
            const int x = peak_x + dx;
            if (x < 0 || x >= static_cast<int>(kExtent.width)) continue;
            const double v = brightness(img->rgba16f(static_cast<std::uint32_t>(x), y));
            if (std::abs(dx) <= 1) core += v;
            if (std::abs(dx) >= 3) wide += v;
        }
    }
    ASSERT_GT(rows, 3) << "the channel crosses the view";
    EXPECT_LT(wide, 0.02 * core) << "light around the channel, relative to the channel";
}

// Allard's law: through a downpour the channel's direct light is attenuated by
// the full extinction (the scattered part becomes a dim halo, not more core).
TEST(GpuPrecipitation, RainDimsTheBoltChannel) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    const std::vector<w::BoltSegment> bolt = test_bolt();
    auto clear = render_precipitation(*g, *pass, 0.0F, bolt, false);
    ASSERT_OK(clear);
    auto downpour = render_precipitation(*g, *pass, 1.0F, bolt, false);
    ASSERT_OK(downpour);
    const float in_clear = brightest_pixel(*clear);
    const float in_rain = brightest_pixel(*downpour);
    // 1.2 km through a 1 km-visibility downpour: T = exp(-3.912 * 1.2) < 1 %.
    EXPECT_LT(in_rain, 2.0F * std::exp(-3.912F * 1.2F) * in_clear);
    EXPECT_GT(in_rain, 1.0F) << "still brighter than the sky";
}

// R22.2.1: the HDR target is pre-exposed, so every radiance the pass writes
// is multiplied by the frame's pre-exposure (coverage is not).
TEST(GpuPrecipitation, OutputIsPreExposed) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    const std::vector<w::BoltSegment> bolt = test_bolt();
    auto full = render_precipitation(*g, *pass, 0.0F, bolt, false, 1.0F, 1.0F);
    ASSERT_OK(full);
    auto quarter = render_precipitation(*g, *pass, 0.0F, bolt, false, 1.0F, 0.25F);
    ASSERT_OK(quarter);
    const float a = brightest_pixel(*full);
    const float b = brightest_pixel(*quarter);
    ASSERT_GT(a, 10.0F);
    EXPECT_NEAR(b / a, 0.25F, 0.01F);
}

// ---- The far layer takes over without a ring (#668) ---------------------------

// The depth-buffer value of a wall at view depth `metres` in rain_frame's
// projection.
[[nodiscard]] float wall_depth(float metres) {
    const r::PrecipitationFrame f = rain_frame(0.0F, 1.0F);
    const glm::vec4 clip = f.proj * glm::vec4(0.0F, 0.0F, -metres, 1.0F);
    return clip.z / clip.w;
}

// Distance from the camera to the wall at view depth `metres` through pixel
// (x, y).
[[nodiscard]] float wall_distance(std::uint32_t x, std::uint32_t y, float metres) {
    const r::PrecipitationFrame f = rain_frame(0.0F, 1.0F);
    const float nx = (static_cast<float>(x) + 0.5F) / static_cast<float>(kExtent.width) * 2.0F - 1.0F;
    const float ny = (static_cast<float>(y) + 0.5F) / static_cast<float>(kExtent.height) * 2.0F - 1.0F;
    const glm::vec3 ray(nx / f.proj[0][0], ny / f.proj[1][1], -1.0F);
    return metres * glm::length(ray);
}

// The haze the far pass draws follows engine::weather::haze_optical_depth:
// in front of a wall inside the near layer's fade band it is the ramp's
// share of the haze in front of a far wall (the old haze started at a
// radius, drawing nothing in front of the near wall and a ring on flat
// ground). The haze's light depends on the view direction alone, so each
// pixel's ratio between the two walls is the ratio of their haze opacities;
// the few drops in front of both walls only spread the ratios (the median).
TEST(GpuPrecipitation, HazeRampsInLikeItsCpuReference) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    constexpr float kIntensity = 0.05F; // few drops; the haze stays measurable
    constexpr float kFar = 40.0F;
    auto far = render_precipitation(*g, *pass, kIntensity, {}, false, wall_depth(kFar));
    ASSERT_OK(far);
    const r::PrecipitationFrameGpu gpu =
        r::pack_precipitation_frame(rain_frame(0.0F, kIntensity), 0);
    const float k = gpu.far.x;
    const float start = gpu.far.y;
    const float end = gpu.layer_centre[0].w;
    ASSERT_GT(k, 0.0F);
    ASSERT_LT(start, end);
    const auto opacity = [&](float d) { return 1.0F - std::exp(-w::haze_optical_depth(d, k, start, end)); };
    for (float near_wall : {0.5F * (start + end), end - 1.0F}) {
        auto near = render_precipitation(*g, *pass, kIntensity, {}, false, wall_depth(near_wall));
        ASSERT_OK(near);
        std::vector<float> ratios;
        for (std::uint32_t y = 0; y < kExtent.height; ++y) {
            for (std::uint32_t x = 0; x < kExtent.width; ++x) {
                const float lit_far = brightness(far->rgba16f(x, y));
                if (!(lit_far > 0.0F)) continue;
                const float expected = opacity(wall_distance(x, y, near_wall)) / opacity(wall_distance(x, y, kFar));
                ratios.push_back(brightness(near->rgba16f(x, y)) / lit_far / expected);
            }
        }
        ASSERT_GT(ratios.size(), kExtent.width * kExtent.height / 2);
        std::nth_element(ratios.begin(), ratios.begin() + static_cast<std::ptrdiff_t>(ratios.size() / 2), ratios.end());
        EXPECT_NEAR(ratios[ratios.size() / 2], 1.0F, 0.05F)
            << "haze in front of a wall " << near_wall << " m away, relative to its CPU reference";
    }
}

// The far sheets stand in for the rain the particles leave: in front of a
// wall inside the near volume they draw nothing (no double rain, no sheet
// line on near ground), in front of a far wall they do.
TEST(GpuPrecipitation, SheetsStayOutOfTheNearVolume) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::PrecipitationPass::create(g->device, g->allocator, g->cache, g->shader_dir, 1);
    ASSERT_OK(pass);
    const auto sheet_pixels = [&](float metres) -> std::expected<int, Error> {
        auto off = render_precipitation(*g, *pass, 1.0F, {}, false, wall_depth(metres), 1.0F, false);
        if (!off) return std::unexpected(off.error());
        auto on = render_precipitation(*g, *pass, 1.0F, {}, false, wall_depth(metres), 1.0F, true);
        if (!on) return std::unexpected(on.error());
        int n = 0;
        for (std::uint32_t y = 0; y < kExtent.height; ++y) {
            for (std::uint32_t x = 0; x < kExtent.width; ++x) {
                n += std::abs(brightness(on->rgba16f(x, y)) - brightness(off->rgba16f(x, y))) > 1e-4F;
            }
        }
        return n;
    };
    const auto near = sheet_pixels(7.0F);
    ASSERT_OK(near);
    EXPECT_EQ(*near, 0) << "sheets drawn in front of a wall inside the near volume";
    const auto far = sheet_pixels(80.0F);
    ASSERT_OK(far);
    EXPECT_GT(*far, static_cast<int>(kExtent.width * kExtent.height / 50)) << "the control: sheets in front of a far wall";
}

} // namespace
