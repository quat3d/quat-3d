// GPU instance culling (R6 / R9.4): the cull kernels match the CPU reference
// (instance_cull.hpp) view by view, and culled rendering lights the same
// pixels as unculled rendering — shadow culling on and off (with CPU- and
// GPU-fitted cascades), and the GBuffer and cascades on every indirect-draw
// fallback.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/hiz_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/instance_cull_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
using engine::core::Error;

using namespace quat::test::cull; // NOLINT(google-build-using-namespace)

std::size_t differing(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    if (a.size() != b.size()) return std::max(a.size(), b.size());
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.size(); ++i) n += a[i] != b[i] ? 1 : 0;
    return n;
}

// The scattered field on a floor, with the passes that light it.
struct Lit {
    asset::MeshAsset     floor;
    asset::MeshAsset     a;
    asset::MeshAsset     b;
    asset::MaterialAsset grey;
    r::MeshPass          mesh;
    r::HiZPass           hiz;
    r::ShadowPass        shadow;
    r::LightingPass      lighting;
};

std::expected<void, Error> make_lit(quat::test::GpuContext& g, Lit& out) {
    auto floor = occ::upload_box(g, {-150.0F, -0.5F, -200.0F}, {150.0F, 0.0F, 30.0F});
    if (!floor) return std::unexpected(floor.error());
    auto a = unit_box(g, false);
    if (!a) return std::unexpected(a.error());
    auto b = unit_box(g, true);
    if (!b) return std::unexpected(b.error());
    auto grey = occ::upload_grey(g);
    if (!grey) return std::unexpected(grey.error());
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    auto hiz = r::HiZPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!hiz) return std::unexpected(hiz.error());
    auto shadow = r::ShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!shadow) return std::unexpected(shadow.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());
    out.floor = std::move(*floor);
    out.a = std::move(*a);
    out.b = std::move(*b);
    out.grey = std::move(*grey);
    out.mesh = std::move(*mesh);
    out.hiz = std::move(*hiz);
    out.shadow = std::move(*shadow);
    out.lighting = std::move(*lighting);
    return {};
}

// GBuffer -> (Hi-Z, when the cascades fit to its depth bounds) -> cascades
// -> lighting of the field (plus the floor, which casts too); returns the
// HDR image, and the frame's cascades in `cascades` when given.
std::expected<quat::test::HostImage, Error> render_lit(quat::test::GpuContext& g, Lit& lit,
                                                       const r::CsmSettings& csm,
                                                       r::GpuCascades* cascades = nullptr) {
    constexpr VkExtent2D extent{320, 240};
    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 4.0F / 3.0F, 0.1F, 150.0F);
    r::InstancedDrawList list = scatter(lit.a, lit.b, &lit.grey);
    r::InstancedDraw floor_draw;
    floor_draw.mesh = &lit.floor;
    floor_draw.material = &lit.grey;
    floor_draw.first_instance = static_cast<std::uint32_t>(list.instances.size());
    floor_draw.instance_count = 1;
    list.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    list.draws.push_back(floor_draw);

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto gbuffer = lit.mesh.add_to_graph(graph, extent, cam.view_proj, list);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    std::expected<r::HiZTargets, Error> hiz = r::HiZTargets{};
    if (csm.gpu_depth_bounds) hiz = lit.hiz.add_to_graph(graph, gbuffer->depth, extent);
    if (!hiz) return std::unexpected(hiz.error());
    auto shadows = lit.shadow.add_to_graph(graph, csm_view(cam), csm,
                                           csm.gpu_depth_bounds ? &*hiz : nullptr, list);
    if (!shadows) return std::unexpected(shadows.error());
    std::expected<rhi::GpuBuffer, Error> fitted = rhi::GpuBuffer{};
    if (cascades != nullptr) {
        fitted = read_back(g, graph, shadows->cascades, sizeof(r::GpuCascades), "read_cascades");
        if (!fitted) return std::unexpected(fitted.error());
    }
    r::DirectionalLightParams sun;
    sun.direction = glm::vec4(k_to_light, 0.0F);
    sun.color = {1.0F, 1.0F, 1.0F, 3.0F};
    sun.ambient = {0.05F, 0.05F, 0.05F, 0.0F};
    r::LightingOcclusion occlusion;
    occlusion.shadows = *shadows;
    occlusion.csm = csm;
    occlusion.projection = cam.proj;
    auto hdr = lit.lighting.add_to_graph(graph, *gbuffer, extent, sun,
                                         glm::inverse(cam.view_proj), cam.position, occlusion);
    if (!hdr) return std::unexpected(hdr.error());
    auto image = quat::test::render_to_host(g, graph, *hdr, extent, 8);
    if (image && cascades != nullptr) {
        (void)fitted->invalidate_mapped();
        std::memcpy(cascades, fitted->mapped(), sizeof(*cascades));
    }
    return image;
}

// Pixels lit at under half the brightest pixel's luminance (shadowed floor).
std::size_t shadowed_pixels(const quat::test::HostImage& img) {
    float peak = 0.0F;
    std::vector<float> luma;
    for (std::uint32_t y = 0; y < img.extent.height; ++y) {
        for (std::uint32_t x = 0; x < img.extent.width; ++x) {
            const glm::vec4 c = img.rgba16f(x, y);
            luma.push_back(0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b);
            peak = std::max(peak, luma.back());
        }
    }
    return static_cast<std::size_t>(
        std::count_if(luma.begin(), luma.end(), [peak](float l) { return l < 0.5F * peak; }));
}

// Offers only `caps` of the device's indirect-draw features until the scope
// ends.
struct SimulateIndirect {
    rhi::Device& device;
    SimulateIndirect(rhi::Device& d, const rhi::Device::IndirectCaps& caps) : device(d) {
        device.simulate_indirect_caps(caps);
    }
    ~SimulateIndirect() { device.simulate_all_indirect(); }
    SimulateIndirect(const SimulateIndirect&) = delete;
    SimulateIndirect& operator=(const SimulateIndirect&) = delete;
};

// Without depth clamp (pancaking) until the scope ends.
struct SimulateNoDepthClamp {
    rhi::Device& device;
    explicit SimulateNoDepthClamp(rhi::Device& d) : device(d) {
        device.simulate_missing_depth_clamp(true);
    }
    ~SimulateNoDepthClamp() { device.simulate_missing_depth_clamp(false); }
    SimulateNoDepthClamp(const SimulateNoDepthClamp&) = delete;
    SimulateNoDepthClamp& operator=(const SimulateNoDepthClamp&) = delete;
};

} // namespace

TEST(GpuInstanceCull, MatchesTheCpuReferenceInEveryView) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto a = unit_box(*g, false);
    ASSERT_OK(a);
    auto b = unit_box(*g, true);
    ASSERT_OK(b);
    const r::InstancedDrawList list = scatter(*a, *b, nullptr);
    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 1.0F, 0.1F, 150.0F);
    const r::GpuCascades cascades =
        r::fit_cascades(csm_view(cam), cpu_fit_settings(), {0.1F, 100.0F}, r::shadow_map_size,
                        g->device.depth_clamp());
    auto cascade_buffer = g->allocator.create_buffer(
        sizeof(cascades),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    ASSERT_OK(cascade_buffer);
    std::memcpy(cascade_buffer->mapped(), &cascades, sizeof(cascades));
    ASSERT_OK(cascade_buffer->flush());

    // Camera, two cascades (one with the projected-size cull), keep-all;
    // the second draw only casts within 40 m of the camera.
    r::InstancedDrawList culled = list;
    culled.draws[1].shadow_distance = 40.0F;
    const std::array<r::CullViewGpu, 4> views{r::camera_cull_view(cam.view_proj),
                                              r::cascade_cull_view(0, 0.0F),
                                              r::cascade_cull_view(3, 2.0F),
                                              r::keep_all_cull_view()};
    r::InstanceBuffer instances;
    auto address = instances.upload(g->device, g->allocator, culled.instances);
    ASSERT_OK(address);
    auto culler = r::InstanceCuller::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(culler);
    ASSERT_TRUE(culler->indirect());

    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    r::InstanceCullInput in;
    in.instances = *address;
    in.views = views;
    in.camera = cam.position;
    in.cascades = graph.import_buffer("test_cascades", cascade_buffer->handle(), sizeof(cascades));
    in.cascades_address = rhi::buffer_device_address(g->device.handle(), *cascade_buffer);
    const r::CullReceiver receiver =
        r::cull_receiver(cam.view, cam.proj, r::cull_receiver_margin_texels(2.0F));
    in.receiver = &receiver;
    ASSERT_OK(culler->add_to_graph(graph, culled, in));
    const r::InstanceCuller::Outputs out = culler->outputs();
    ASSERT_TRUE(out.visible.valid());
    const std::size_t n = culled.instances.size();
    const std::size_t commands = culler->command_count();
    // (one + two submeshes) x one level x (solid, fading)
    ASSERT_EQ(commands, 6U);
    // Two {index, fade} entries of room per instance.
    auto visible = read_back(*g, graph, out.visible, views.size() * 2 * n * 8, "test_visible");
    ASSERT_OK(visible);
    auto cmds = read_back(*g, graph, out.commands, views.size() * commands * 20, "test_commands");
    ASSERT_OK(cmds);
    auto counts = read_back(*g, graph, out.draw_counts, views.size() * 2 * 2 * 4, "test_counts");
    ASSERT_OK(counts);
    ASSERT_OK(run(*g, graph));

    const std::vector<std::uint32_t> vis = host_u32(*visible, views.size() * 2 * n * 2);
    const std::vector<std::uint32_t> cmd = host_u32(*cmds, views.size() * commands * 5);
    const std::vector<std::uint32_t> cnt = host_u32(*counts, views.size() * 2 * 2);

    std::vector<glm::mat4> models;
    for (const r::InstanceData& d : culled.instances) models.push_back(d.model);
    std::array<r::CullDrawGpu, 2> draws{};
    std::uint32_t first_command = 0;
    for (std::size_t d = 0; d < 2; ++d) {
        const r::InstancedDraw& src = culled.draws[d];
        draws[d].local_sphere = {0.0F, 0.0F, 0.0F, std::sqrt(3.0F) * 0.5F};
        draws[d].first_instance = src.first_instance;
        draws[d].instance_count = src.instance_count;
        draws[d].first_command = first_command;
        draws[d].command_count = 2 * static_cast<std::uint32_t>(src.mesh->submeshes.size());
        draws[d].shadow_distance = src.shadow_distance;
        first_command += draws[d].command_count;
    }

    // A half's survivor count, from its first command when the half is drawn
    // at all. The draw counts are written on both paths; the commands of an
    // empty half only without draw counts (with them they are never read and
    // keep whatever the buffer held, #390 / #417 review).
    const auto survivors = [&](std::size_t v, std::size_t d, std::uint32_t first,
                               std::uint32_t half) -> std::uint32_t {
        if (cnt[(v * 2 + d) * 2 + half] == 0U) return 0U;
        return cmd[(v * commands + first) * 5 + 1];
    };

    std::size_t compared = 0;
    for (std::size_t v = 0; v < views.size(); ++v) {
        const r::ResolvedCullView rv = r::resolve_cull_view(views[v], cascades, &receiver);
        for (std::size_t d = 0; d < 2; ++d) {
            const r::CullDrawGpu& dr = draws[d];
            // The GPU's survivors of this draw, in its range of the list.
            // Solid survivors, then (R9.4.2) the casters fading out over
            // their caster distance's last metres, both at LOD 0.
            const std::uint32_t submeshes = dr.command_count / 2;
            const bool solid_drawn = cnt[(v * 2 + d) * 2] > 0U;
            const bool fading_drawn = cnt[(v * 2 + d) * 2 + 1] > 0U;
            const std::uint32_t kept = survivors(v, d, dr.first_command, 0);
            const std::uint32_t faded = survivors(v, d, dr.first_command + submeshes, 1);
            ASSERT_LE(kept + faded, dr.instance_count);
            if (dr.shadow_distance <= 0.0F || !rv.shadow) EXPECT_EQ(faded, 0U);
            std::vector<std::uint32_t> gpu;
            for (std::uint32_t k = 0; k < kept + faded; ++k) {
                const std::size_t at = (v * 2 * n + 2 * dr.first_instance + k) * 2;
                gpu.push_back(vis[at]);
                float fade = 0.0F;
                std::memcpy(&fade, &vis[at + 1], sizeof(fade));
                if (k < kept) {
                    EXPECT_EQ(fade, 1.0F);
                } else {
                    EXPECT_GT(fade, 0.0F);
                    EXPECT_LE(fade, 1.0F);
                }
            }
            // A bucket lists its instances in index order, run to run (#599).
            EXPECT_TRUE(std::is_sorted(gpu.begin(), gpu.begin() + kept) &&
                        std::adjacent_find(gpu.begin(), gpu.begin() + kept) == gpu.begin() + kept)
                << "view " << v << " draw " << d << ": solid entries out of order";
            EXPECT_TRUE(std::is_sorted(gpu.begin() + kept, gpu.end()) &&
                        std::adjacent_find(gpu.begin() + kept, gpu.end()) == gpu.end())
                << "view " << v << " draw " << d << ": fading entries out of order";
            std::sort(gpu.begin(), gpu.end());
            ASSERT_EQ(std::adjacent_find(gpu.begin(), gpu.end()), gpu.end()) << "duplicate slot";
            // Every instance the reference decides with a margin (radius
            // +-0.1 %) must agree; ones on a boundary may go either way.
            for (std::uint32_t k = 0; k < dr.instance_count; ++k) {
                const std::uint32_t i = dr.first_instance + k;
                const glm::vec4 s = r::world_sphere(models[i], dr.local_sphere);
                const bool lo = r::cull_accepts(rv, dr, {glm::vec3(s), s.w * 0.999F}, cam.position);
                const bool hi = r::cull_accepts(rv, dr, {glm::vec3(s), s.w * 1.001F}, cam.position);
                if (lo != hi) continue;
                EXPECT_EQ(std::binary_search(gpu.begin(), gpu.end(), i), lo)
                    << "view " << v << " draw " << d << " instance " << i;
                ++compared;
            }
            // Each submesh's solid command: its index range, the
            // survivors, the bucket start (twice the draw's first
            // instance). An empty half has a draw count of 0; without draw
            // counts (lavapipe) every command is drawn, so its commands are
            // zeroed, while with them they are never read and are left as
            // they were (#390). The fading half likewise, after the solid
            // bucket.
            const bool zeroed = !culler->uses_draw_count();
            for (std::uint32_t c = 0; c < submeshes; ++c) {
                const std::size_t at = (v * commands + dr.first_command + c) * 5;
                const asset::SubMesh& sm = culled.draws[d].mesh->submeshes[c];
                if (solid_drawn || zeroed) {
                    EXPECT_EQ(cmd[at + 0], kept > 0 ? sm.index_count : 0U);
                    EXPECT_EQ(cmd[at + 1], kept);
                    EXPECT_EQ(cmd[at + 2], kept > 0 ? sm.index_offset : 0U);
                    EXPECT_EQ(cmd[at + 3], 0U);
                    EXPECT_EQ(cmd[at + 4], kept > 0 ? 2 * dr.first_instance : 0U);
                }
                const std::size_t fading = (v * commands + dr.first_command + submeshes + c) * 5;
                if (fading_drawn || zeroed) EXPECT_EQ(cmd[fading + 1], faded);
                if (fading_drawn) EXPECT_EQ(cmd[fading + 4], 2 * dr.first_instance + kept);
            }
            // A half is drawn with all its submeshes or not at all, and a
            // drawn half is never empty.
            EXPECT_EQ(cnt[(v * 2 + d) * 2], solid_drawn ? submeshes : 0U);
            EXPECT_EQ(cnt[(v * 2 + d) * 2 + 1], fading_drawn ? submeshes : 0U);
            EXPECT_EQ(solid_drawn, kept > 0U);
            EXPECT_EQ(fading_drawn, faded > 0U);
        }
    }
    EXPECT_GT(compared, views.size() * n * 9 / 10);
    // The views really cull: the camera keeps a fraction, keep-all all.
    const auto kept_in = [&](std::size_t v) {
        return survivors(v, 0, draws[0].first_command, 0) +
               survivors(v, 1, draws[1].first_command, 0);
    };
    EXPECT_LT(kept_in(0), n / 2);
    EXPECT_LT(kept_in(1), n / 2);
    EXPECT_EQ(kept_in(3), n);
}

// A bucket's entries come out in instance index order, the same on every
// run (#599). The slot of a survivor used to come from an atomic across
// workgroups, so the order of a draw's instances, and with it which of two
// overlapping fragments wins a tie or blends last, depended on how the
// device scheduled the workgroups. Many chunks (a draw of 5000 instances is
// 79) and a draw whose count is not a multiple of the chunk size, so the
// second one's first chunk is not the first of its range.
TEST(GpuInstanceCull, ListsEachBucketInInstanceOrderOnEveryRun) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto box = unit_box(*g, false);
    ASSERT_OK(box);
    r::InstancedDrawList list;
    std::uint32_t        seed = 777U;
    const auto rnd = [&seed]() {
        seed = seed * 1664525U + 1013904223U;
        return static_cast<float>(seed >> 8) / 16777216.0F;
    };
    for (const std::uint32_t count : {5000U, 301U}) {
        r::InstancedDraw draw;
        draw.mesh = &*box;
        draw.first_instance = static_cast<std::uint32_t>(list.instances.size());
        for (std::uint32_t i = 0; i < count; ++i) {
            const glm::vec3 p(rnd() * 400.0F - 200.0F, rnd() * 3.0F, rnd() * 400.0F - 300.0F);
            list.instances.push_back(r::make_instance_data(glm::translate(glm::mat4(1.0F), p)));
        }
        draw.instance_count = count;
        list.draws.push_back(draw);
    }
    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 1.0F, 0.1F, 150.0F);
    const std::array<r::CullViewGpu, 2> views{r::camera_cull_view(cam.view_proj),
                                              r::keep_all_cull_view()};
    r::InstanceBuffer instances;
    auto address = instances.upload(g->device, g->allocator, list.instances);
    ASSERT_OK(address);
    auto culler = r::InstanceCuller::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(culler);
    ASSERT_TRUE(culler->indirect());

    const std::size_t n = list.instances.size();
    std::vector<std::vector<std::uint32_t>> camera_lists; // per run: draw 0's, then draw 1's
    for (int run_index = 0; run_index < 4; ++run_index) {
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        r::InstanceCullInput in;
        in.instances = *address;
        in.views = views;
        in.camera = cam.position;
        ASSERT_OK(culler->add_to_graph(graph, list, in));
        const r::InstanceCuller::Outputs out = culler->outputs();
        ASSERT_TRUE(out.visible.valid());
        const std::size_t commands = culler->command_count();
        ASSERT_EQ(commands, 4U); // two draws x one submesh x (solid, fading)
        auto visible = read_back(*g, graph, out.visible, views.size() * 2 * n * 8, "test_visible");
        ASSERT_OK(visible);
        auto cmds = read_back(*g, graph, out.commands, views.size() * commands * 20, "test_commands");
        ASSERT_OK(cmds);
        auto counts = read_back(*g, graph, out.draw_counts, views.size() * 2 * 2 * 4, "test_counts");
        ASSERT_OK(counts);
        ASSERT_OK(run(*g, graph));
        const std::vector<std::uint32_t> vis = host_u32(*visible, views.size() * 2 * n * 2);
        const std::vector<std::uint32_t> cmd = host_u32(*cmds, views.size() * commands * 5);
        const std::vector<std::uint32_t> cnt = host_u32(*counts, views.size() * 2 * 2);

        std::vector<std::uint32_t> camera_list;
        for (std::size_t v = 0; v < views.size(); ++v) {
            for (std::size_t d = 0; d < list.draws.size(); ++d) {
                const r::InstancedDraw& draw = list.draws[d];
                const std::uint32_t kept =
                    cnt[(v * 2 + d) * 2] == 0U ? 0U : cmd[(v * commands + d * 2) * 5 + 1];
                std::vector<std::uint32_t> entries;
                for (std::uint32_t k = 0; k < kept; ++k) {
                    entries.push_back(vis[(v * 2 * n + 2 * draw.first_instance + k) * 2]);
                }
                if (v == 1) {
                    // Keep-all: every instance, in order.
                    ASSERT_EQ(kept, draw.instance_count);
                    for (std::uint32_t k = 0; k < kept; ++k) {
                        ASSERT_EQ(entries[k], draw.first_instance + k)
                            << "run " << run_index << " draw " << d << " slot " << k;
                    }
                } else {
                    // The camera's survivors: some, not all, in ascending order.
                    EXPECT_GT(kept, 0U);
                    EXPECT_LT(kept, draw.instance_count);
                    EXPECT_TRUE(std::adjacent_find(entries.begin(), entries.end(),
                                                   std::greater_equal<>()) == entries.end())
                        << "run " << run_index << " draw " << d << ": entries out of order";
                    camera_list.insert(camera_list.end(), entries.begin(), entries.end());
                }
            }
        }
        camera_lists.push_back(std::move(camera_list));
    }
    for (std::size_t i = 1; i < camera_lists.size(); ++i) {
        EXPECT_EQ(camera_lists[i], camera_lists[0]) << "run " << i << " differs from run 0";
    }
}

// The lit frame of the scattered field on a floor: culled casters (camera,
// cascade volumes, receiver slices) must leave every pixel unchanged.
TEST(GpuInstanceCull, CulledShadowsLightTheSamePixels) {
    QUAT_REQUIRE_GPU(g);
    Lit lit;
    ASSERT_OK(make_lit(*g, lit));
    r::CsmSettings off = cpu_fit_settings();
    off.gpu_culling = false;
    auto reference = render_lit(*g, lit, off);
    ASSERT_OK(reference);
    // Shadows land on the floor (some pixels are much darker than others).
    ASSERT_GT(shadowed_pixels(*reference), 500U);

    // Culling alone (no projected-size cull) lights exactly the same pixels.
    r::CsmSettings on = cpu_fit_settings();
    on.caster_min_texels = 0.0F;
    auto culled = render_lit(*g, lit, on);
    ASSERT_OK(culled);
    EXPECT_EQ(differing(reference->bytes, culled->bytes), 0U);

    // The projected-size cull drops only small casters from coarse
    // cascades: few pixels change.
    on.caster_min_texels = 4.0F;
    auto small = render_lit(*g, lit, on);
    ASSERT_OK(small);
    EXPECT_LT(differing(reference->bytes, small->bytes), reference->bytes.size() / 50);
}

// The live path: cascades fitted on the GPU to this frame's Hi-Z depth
// bounds (csm_setup.slang), which set the slice start and, with depth clamp,
// the pancaked caster reach that the receiver and near-extrusion tests use.
TEST(GpuInstanceCull, GpuFittedCascadesLightTheSamePixels) {
    QUAT_REQUIRE_GPU(g);
    const bool can_pancake = g->device.depth_clamp();
    for (const bool pancaked : {true, false}) {
        if (pancaked && !can_pancake) continue;
        SCOPED_TRACE(pancaked ? "depth clamp (pancaked casters)" : "no depth clamp");
        std::optional<SimulateNoDepthClamp> no_clamp;
        if (!pancaked) no_clamp.emplace(g->device);
        Lit lit;
        ASSERT_OK(make_lit(*g, lit));
        r::CsmSettings off = cpu_fit_settings();
        off.gpu_depth_bounds = true;
        off.gpu_culling = false;
        r::GpuCascades fitted;
        auto reference = render_lit(*g, lit, off, &fitted);
        ASSERT_OK(reference);
        ASSERT_GT(shadowed_pixels(*reference), 500U);
        // The fit really ran: the slice starts at the nearest visible depth
        // (past the near plane), and pancaking reports the caster reach.
        EXPECT_GT(fitted.params.y, 0.5F);
        if (pancaked) {
            EXPECT_GT(fitted.limits.y, 0.0F);
        } else {
            EXPECT_EQ(fitted.limits.y, 0.0F);
        }

        r::CsmSettings on = off;
        on.gpu_culling = true;
        on.caster_min_texels = 0.0F;
        auto culled = render_lit(*g, lit, on);
        ASSERT_OK(culled);
        EXPECT_EQ(differing(reference->bytes, culled->bytes), 0U);
    }
}

// Every fallback below the full indirect path (count + multi-draw): the
// GPU-written commands one call each without drawIndirectCount, one call
// per command without multiDrawIndirect, and direct unculled draws without
// drawIndirectFirstInstance.
TEST(GpuInstanceCull, IndirectFallbacksDrawTheSameImages) {
    QUAT_REQUIRE_GPU(g);
    const rhi::Device::IndirectCaps all = g->device.indirect_caps();
    Lit lit;
    ASSERT_OK(make_lit(*g, lit));
    r::CsmSettings csm = cpu_fit_settings();
    csm.caster_min_texels = 0.0F;
    auto culled = render_lit(*g, lit, csm);
    ASSERT_OK(culled);
    ASSERT_GT(shadowed_pixels(*culled), 500U);

    struct Case {
        const char*                 name;
        rhi::Device::IndirectCaps   caps;
    };
    const std::array<Case, 3> cases{{
        {"multi-draw without draw count", {true, true, false}},
        {"single-command indirect", {true, false, false}},
        {"direct draws", {false, false, false}},
    }};
    for (const Case& c : cases) {
        SCOPED_TRACE(c.name);
        if ((c.caps.first_instance && !all.first_instance) ||
            (c.caps.multi_draw && !all.multi_draw)) {
            continue; // the device cannot offer this combination
        }
        const SimulateIndirect simulated(g->device, c.caps);
        Lit fallback;
        ASSERT_OK(make_lit(*g, fallback));
        auto image = render_lit(*g, fallback, csm);
        ASSERT_OK(image);
        EXPECT_EQ(differing(culled->bytes, image->bytes), 0U);
    }
}
