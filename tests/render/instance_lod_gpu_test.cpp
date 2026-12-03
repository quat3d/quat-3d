// Instance LOD on the GPU (R9.4.2): the cull kernels select the same levels,
// buckets, fades and history words as the CPU reference (instance_cull.hpp,
// instance_lod.hpp) over a moving camera, in a camera and two cascade views
// (with a caster-distance fade); the
// commands draw each non-empty level's ranges; and a crossfade between two
// levels covers every pixel exactly once in the real GBuffer pipelines.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/grass_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/instance_cull.hpp"
#include "engine/renderer/instance_cull_pass.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "engine/renderer/instance_lod_history.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

using namespace quat::test::cull; // NOLINT(google-build-using-namespace)

// Gives `mesh` `levels` levels: level l of each submesh is the first
// 1 / (l + 1) of its triangles (`identical`: the whole range at every
// level, so a crossfade must look exactly like no LOD at all).
void add_levels(asset::MeshAsset& mesh, std::uint32_t levels, bool identical) {
    mesh.lod_count = levels;
    mesh.lods.clear();
    for (std::uint32_t l = 1; l < levels; ++l) {
        for (const asset::SubMesh& sm : mesh.submeshes) {
            const std::uint32_t tris =
                identical ? sm.index_count / 3 : std::max(1U, sm.index_count / 3 / (l + 1));
            mesh.lods.push_back({sm.index_offset, tris * 3});
        }
        mesh.lod_error[l] = 0.01F * static_cast<float>(l);
    }
}

void key_instances(r::InstancedDrawList& list) {
    for (std::size_t i = 0; i < list.instances.size(); ++i) {
        r::set_lod_key(list.instances[i], static_cast<std::uint32_t>(i), 7);
    }
}

float as_float(std::uint32_t bits) {
    float f = 0.0F;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

using Entries = std::vector<std::pair<std::uint32_t, float>>; // (bucket, fade), sorted

// Per instance, the entries of (view v, draw d) in reference buckets.
std::map<std::uint32_t, Entries> by_instance(const r::CullBuckets& buckets) {
    std::map<std::uint32_t, Entries> out;
    for (std::uint32_t b = 0; b < r::lod_bucket_count; ++b) {
        for (const r::CullEntry& e : buckets[b]) out[e.index].emplace_back(b, e.fade);
    }
    for (auto& [i, entries] : out) std::sort(entries.begin(), entries.end());
    return out;
}

bool same_entries(const Entries& a, const Entries& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t k = 0; k < a.size(); ++k) {
        if (a[k].first != b[k].first || std::abs(a[k].second - b[k].second) > 1e-5F) return false;
    }
    return true;
}

TEST(GpuInstanceLod, MatchesTheCpuReferenceOverFrames) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto a = unit_box(*g, false);
    ASSERT_OK(a);
    auto b = unit_box(*g, true);
    ASSERT_OK(b);
    add_levels(*a, 4, false);
    add_levels(*b, 3, false);
    r::InstancedDrawList list = scatter(*a, *b, nullptr);
    key_instances(list);
    list.draws[1].lod_bias = 0.5F;
    // Draw 1's casters also fade out over the last 4 m of 40 m.
    list.draws[1].shadow_distance = 40.0F;
    const std::size_t n = list.instances.size();

    r::InstanceBuffer instances;
    auto address = instances.upload(g->device, g->allocator, list.instances);
    ASSERT_OK(address);
    auto culler = r::InstanceCuller::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(culler);
    ASSERT_TRUE(culler->indirect());
    r::InstanceLodHistory history(g->device.handle(), g->allocator);
    auto cascade_buffer = g->allocator.create_buffer(
        sizeof(r::GpuCascades),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    ASSERT_OK(cascade_buffer);

    // The draws as the culler lists them (instance_cull.hpp CullDrawGpu).
    std::array<r::CullDrawGpu, 2> draws{};
    std::uint32_t ranges = 0;
    for (std::size_t d = 0; d < 2; ++d) {
        const r::InstancedDraw& src = list.draws[d];
        const auto subs = static_cast<std::uint32_t>(src.mesh->submeshes.size());
        draws[d].local_sphere = {0.0F, 0.0F, 0.0F, std::sqrt(3.0F) * 0.5F};
        draws[d].first_instance = src.first_instance;
        draws[d].instance_count = src.instance_count;
        draws[d].first_command = 2 * ranges;
        draws[d].command_count = 2 * src.mesh->lod_count * subs;
        draws[d].lod_bias = src.lod_bias;
        draws[d].lod_count = src.mesh->lod_count;
        draws[d].shadow_distance = src.shadow_distance;
        ranges += src.mesh->lod_count * subs;
    }

    r::CullLodInput lod;
    lod.settings.crossfade_frames = 3;
    lod.shadow_bias = 1.0F;
    std::vector<std::uint32_t> words; // the GPU history after the last frame
    std::size_t compared = 0;
    std::size_t decided = 0;
    std::size_t fading_seen = 0;
    std::size_t shadow_fades = 0;
    std::set<std::uint32_t> levels_seen;
    for (std::uint32_t f = 0; f < 7; ++f) {
        // The camera backs away (levels coarsen and crossfade), then holds
        // (the fades complete).
        const float back = 8.0F * static_cast<float>(std::min(f, 3U));
        const occ::Camera cam = occ::look_at(k_eye + glm::vec3(0.0F, 0.0F, back), k_target,
                                             60.0F, 1.0F, 0.1F, 150.0F);
        const r::GpuCascades cascades =
            r::fit_cascades(csm_view(cam), cpu_fit_settings(), {0.1F, 100.0F},
                            r::shadow_map_size, g->device.depth_clamp());
        std::memcpy(cascade_buffer->mapped(), &cascades, sizeof(cascades));
        ASSERT_OK(cascade_buffer->flush());
        const std::array<r::CullViewGpu, 3> views{r::camera_cull_view(cam.view_proj),
                                                  r::cascade_cull_view(1, 0.0F, 720.0F),
                                                  r::cascade_cull_view(3, 0.0F, 720.0F)};
        const std::size_t nv = views.size();

        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        r::InstanceCullInput in;
        in.instances = *address;
        in.views = views;
        in.camera = cam.position;
        in.cascades = graph.import_buffer("test_cascades", cascade_buffer->handle(),
                                          sizeof(cascades));
        in.cascades_address = rhi::buffer_device_address(g->device.handle(), *cascade_buffer);
        in.lod = lod;
        in.history = &history;
        in.lod_slots = static_cast<std::uint32_t>(n);
        ASSERT_OK(culler->add_to_graph(graph, list, in));
        const r::InstanceCuller::Outputs out = culler->outputs();
        ASSERT_TRUE(out.history.valid());
        const std::uint32_t slots = history.slots();
        ASSERT_GE(slots, n);
        if (words.empty()) words.assign(nv * slots, 0U); // a new history is cleared
        const std::size_t cmds = culler->command_count();
        ASSERT_EQ(cmds, 2U * ranges);
        const std::size_t buckets = nv * 2 * r::lod_bucket_count;
        auto vis = read_back(*g, graph, out.visible, nv * 2 * n * 8, "t_vis");
        auto cnt = read_back(*g, graph, out.counts, buckets * 4, "t_cnt");
        auto off = read_back(*g, graph, out.offsets, buckets * 4, "t_off");
        auto cmd = read_back(*g, graph, out.commands, nv * cmds * 20, "t_cmd");
        auto dc = read_back(*g, graph, out.draw_counts, nv * 2 * 2 * 4, "t_dc");
        auto hist = read_back(*g, graph, out.history, nv * slots * 4, "t_hist");
        ASSERT_OK(vis);
        ASSERT_OK(cnt);
        ASSERT_OK(off);
        ASSERT_OK(cmd);
        ASSERT_OK(dc);
        ASSERT_OK(hist);
        ASSERT_OK(run(*g, graph));
        const std::vector<std::uint32_t> gv = host_u32(*vis, nv * 2 * n * 2);
        const std::vector<std::uint32_t> gc = host_u32(*cnt, buckets);
        const std::vector<std::uint32_t> go = host_u32(*off, buckets);
        const std::vector<std::uint32_t> gm = host_u32(*cmd, nv * cmds * 5);
        const std::vector<std::uint32_t> gd = host_u32(*dc, nv * 2 * 2);
        const std::vector<std::uint32_t> gh = host_u32(*hist, nv * slots);

        // The reference from the history this frame started with (the GPU's
        // own words, so a boundary disagreement does not carry over), with
        // every radius nudged down and up by 0.1 %: what both agree on is
        // decided.
        r::CullLodInput l = lod;
        l.frame = history.frame();
        const auto reference = [&](float scale, std::vector<std::uint32_t>& state) {
            std::array<r::CullDrawGpu, 2> nudged = draws;
            for (r::CullDrawGpu& d : nudged) d.local_sphere.w *= scale;
            return r::reference_cull(views, cascades, nudged, list.instances, cam.position,
                                     nullptr, l, state, slots);
        };
        std::vector<std::uint32_t> lo_words = words;
        std::vector<std::uint32_t> hi_words = words;
        const auto lo = reference(0.999F, lo_words);
        const auto hi = reference(1.001F, hi_words);

        for (std::size_t v = 0; v < nv; ++v) {
            for (std::size_t d = 0; d < 2; ++d) {
                const r::CullDrawGpu& dr = draws[d];
                const std::size_t base = (v * 2 + d) * r::lod_bucket_count;
                // The GPU's entries, bucket by bucket.
                std::map<std::uint32_t, Entries> gpu;
                std::uint32_t expected_offset = 0;
                for (std::uint32_t bk = 0; bk < r::lod_bucket_count; ++bk) {
                    EXPECT_EQ(go[base + bk], expected_offset);
                    expected_offset += gc[base + bk];
                    if (bk >= r::max_instance_lods && v >= 1) {
                        // Shadow views never crossfade levels, but casters
                        // fade out over their caster distance's last metres.
                        if (dr.shadow_distance <= 0.0F) EXPECT_EQ(gc[base + bk], 0U);
                        shadow_fades += gc[base + bk];
                    }
                    if (gc[base + bk] > 0) levels_seen.insert(bk % r::max_instance_lods);
                    if (bk >= r::max_instance_lods && v == 0) fading_seen += gc[base + bk];
                    for (std::uint32_t k = 0; k < gc[base + bk]; ++k) {
                        const std::size_t at = (v * 2 * n + 2 * dr.first_instance +
                                                go[base + bk] + k) * 2;
                        gpu[gv[at]].emplace_back(bk, as_float(gv[at + 1]));
                    }
                }
                ASSERT_LE(expected_offset, 2 * dr.instance_count);
                for (auto& [i, e] : gpu) std::sort(e.begin(), e.end());
                const auto want_lo = by_instance(lo[v][d]);
                const auto want_hi = by_instance(hi[v][d]);
                for (std::uint32_t k = 0; k < dr.instance_count; ++k) {
                    const std::uint32_t i = dr.first_instance + k;
                    const auto el = want_lo.find(i);
                    const auto eh = want_hi.find(i);
                    const Entries none;
                    const Entries& wl = el == want_lo.end() ? none : el->second;
                    const Entries& wh = eh == want_hi.end() ? none : eh->second;
                    ++compared;
                    if (wl != wh) continue;
                    ++decided;
                    const auto got = gpu.find(i);
                    // Same buckets; fades equal up to the shader's division
                    // (an ulp or so of the quantised share).
                    EXPECT_TRUE(same_entries(got == gpu.end() ? none : got->second, wl))
                        << "frame " << f << " view " << v << " draw " << d << " instance " << i;
                    EXPECT_EQ(gh[v * slots + i], lo_words[v * slots + i])
                        << "history, frame " << f << " view " << v << " instance " << i;
                }
                // Commands per half: each non-empty level's submesh ranges
                // with the bucket's count and start, compacted; then zeros.
                const std::uint32_t levels = dr.lod_count;
                const std::uint32_t per_half = dr.command_count / 2;
                const std::uint32_t subs = per_half / levels;
                const asset::MeshAsset& mesh = *list.draws[d].mesh;
                for (std::uint32_t half = 0; half < 2; ++half) {
                    std::uint32_t written = 0;
                    const std::size_t first = v * cmds + dr.first_command + half * per_half;
                    for (std::uint32_t lv = 0; lv < levels; ++lv) {
                        const std::uint32_t bk = half * r::max_instance_lods + lv;
                        if (gc[base + bk] == 0) continue;
                        for (std::uint32_t s = 0; s < subs; ++s, ++written) {
                            const std::size_t at = (first + written) * 5;
                            const asset::SubMeshLod range = mesh.lod_range(lv, s);
                            EXPECT_EQ(gm[at + 0], range.index_count);
                            EXPECT_EQ(gm[at + 1], gc[base + bk]);
                            EXPECT_EQ(gm[at + 2], range.index_offset);
                            EXPECT_EQ(gm[at + 4], 2 * dr.first_instance + go[base + bk]);
                        }
                    }
                    EXPECT_EQ(gd[(v * 2 + d) * 2 + half], written);
                    // Without a draw count every command of the half is
                    // drawn, so the unused ones must be empty. With one
                    // (any driver but lavapipe, rhi::indirect_count_state_is_per_draw)
                    // they are never read and keep an earlier frame's
                    // values (#390: the NVIDIA L4 showed counts 1, 3, 6).
                    if (culler->uses_draw_count()) continue;
                    for (std::uint32_t k = written; k < per_half; ++k) {
                        EXPECT_EQ(gm[(first + k) * 5 + 1], 0U);
                    }
                }
            }
        }
        words = gh;
    }
    EXPECT_GT(decided, compared * 9 / 10);
    EXPECT_GT(fading_seen, 0U);           // the camera's move crossfaded instances
    EXPECT_GT(shadow_fades, 0U);          // and casters faded at their distance
    EXPECT_GE(levels_seen.size(), 3U);    // and spread them over the levels
}

// A crossfade between two identical levels must draw exactly the image
// without LODs: the outgoing and incoming dithers cover complementary
// pixels.
TEST(GpuInstanceLod, CrossfadeCoversEveryPixelOnce) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto a = unit_box(*g, false);
    ASSERT_OK(a);
    auto b = unit_box(*g, true);
    ASSERT_OK(b);
    add_levels(*a, 4, true);
    add_levels(*b, 3, true);
    auto grey = occ::upload_grey(*g);
    ASSERT_OK(grey);
    r::InstancedDrawList list = scatter(*a, *b, &*grey);
    key_instances(list);
    constexpr VkExtent2D extent{320, 240};
    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 4.0F / 3.0F, 0.1F, 150.0F);

    std::uint32_t frame_number = 0; // the app's frame: steps the dither
    const auto render = [&](r::MeshPass& pass, const r::LodSettings& settings,
                            std::uint32_t* fading) -> std::expected<quat::test::HostImage, Error> {
        pass.set_lod(settings, static_cast<std::uint32_t>(list.instances.size()), frame_number++);
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        auto targets = pass.add_to_graph(graph, extent, cam.view_proj, list);
        if (!targets) return std::unexpected(targets.error());
        std::expected<rhi::GpuBuffer, Error> counts = std::unexpected(Error{"unused"});
        if (fading != nullptr) {
            counts = read_back(*g, graph, pass.culler().outputs().draw_counts, 2 * 2 * 4, "t_dc");
            if (!counts) return std::unexpected(counts.error());
        }
        auto img = quat::test::render_to_host(*g, graph, targets->albedo, extent, 4);
        if (img && fading != nullptr) {
            const std::vector<std::uint32_t> dc = host_u32(*counts, 4);
            *fading = dc[1] + dc[3];
        }
        return img;
    };

    r::LodSettings off;
    off.enabled = false;
    auto plain_pass = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer,
                                          g->shader_dir);
    ASSERT_OK(plain_pass);
    auto reference = render(*plain_pass, off, nullptr);
    ASSERT_OK(reference);

    // Everything at LOD 0, then every instance switches to its coarsest
    // level: mid-fade both are drawn, dithered.
    auto pass = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir,
                                    std::make_shared<r::InstanceLodHistory>(g->device.handle(),
                                                                            g->allocator));
    ASSERT_OK(pass);
    r::LodSettings fine;
    fine.screen_threshold_1 = fine.screen_threshold_2 = fine.screen_threshold_3 = 0.0F;
    fine.crossfade_frames = 4;
    r::LodSettings coarse = fine;
    coarse.screen_threshold_1 = coarse.screen_threshold_2 = coarse.screen_threshold_3 = 4.0F;
    std::uint32_t fading = 0;
    auto settled = render(*pass, fine, &fading);
    ASSERT_OK(settled);
    EXPECT_EQ(fading, 0U);
    auto mid = render(*pass, coarse, &fading);
    ASSERT_OK(mid);
    EXPECT_GT(fading, 0U) << "the switch must crossfade";
    std::size_t covered = 0;
    for (std::size_t i = 3; i < reference->bytes.size(); i += 4) covered += reference->bytes[i] > 0;
    ASSERT_GT(covered, 1000U);
    EXPECT_EQ(reference->bytes, settled->bytes);
    EXPECT_EQ(reference->bytes, mid->bytes);
}

// A seasonal material (R25.2) mid-crossfade: the leaf drop and the dither
// compose (either discards), so the image is exactly the one without LODs —
// the kept leaves are covered once, the dropped ones by neither level. The
// shadow casters compose the same discards (GpuShadowDither.
// SeasonalCasterFadeKeepsTheLeafDrop), and GpuSeasonalFoliage checks both
// passes' leaf drop against the CPU reference, so the two passes keep the
// same coverage through a crossfade.
TEST(GpuInstanceLod, SeasonalCrossfadeKeepsTheLeafDrop) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto box = unit_box(*g, false);
    ASSERT_OK(box);
    add_levels(*box, 2, true);
    asset::PbrMaterialParams leaves;
    leaves.base_color_factor = {0.1F, 0.5F, 0.1F, 1.0F};
    leaves.flags = asset::material_seasonal;
    leaves.season_ramp.fill(glm::vec4(1.0F, 1.0F, 1.0F, 0.5F)); // half the leaves all year
    auto material = asset::upload_material(leaves, {}, g->allocator, g->transfer);
    ASSERT_OK(material);
    r::InstancedDrawList list;
    r::InstancedDraw d;
    d.mesh = &*box;
    d.material = &*material;
    for (int i = 0; i < 12; ++i) {
        const glm::vec3 p(static_cast<float>(i % 4) * 3.0F - 4.5F, 1.0F,
                          -6.0F - static_cast<float>(i / 4) * 3.0F);
        list.instances.push_back(r::make_instance_data(
            glm::scale(glm::translate(glm::mat4(1.0F), p), glm::vec3(2.5F))));
    }
    d.instance_count = static_cast<std::uint32_t>(list.instances.size());
    list.draws.push_back(d);
    key_instances(list);
    constexpr VkExtent2D extent{320, 240};
    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 4.0F / 3.0F, 0.1F, 150.0F);

    std::uint32_t frame_number = 0;
    const auto render = [&](r::MeshPass& pass, const r::LodSettings& settings,
                            std::uint32_t* fading, std::optional<float> phase = 0.375F)
        -> std::expected<quat::test::HostImage, Error> {
        pass.set_lod(settings, static_cast<std::uint32_t>(list.instances.size()), frame_number++);
        pass.set_season_phase(phase); // summer by default
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        auto targets = pass.add_to_graph(graph, extent, cam.view_proj, list);
        if (!targets) return std::unexpected(targets.error());
        std::expected<rhi::GpuBuffer, Error> counts = std::unexpected(Error{"unused"});
        if (fading != nullptr) {
            counts = read_back(*g, graph, pass.culler().outputs().draw_counts, 2 * 4, "t_dc");
            if (!counts) return std::unexpected(counts.error());
        }
        auto img = quat::test::render_to_host(*g, graph, targets->albedo, extent, 4);
        if (img && fading != nullptr) *fading = host_u32(*counts, 2)[1];
        return img;
    };

    r::LodSettings off;
    off.enabled = false;
    auto plain = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(plain);
    auto reference = render(*plain, off, nullptr);
    ASSERT_OK(reference);
    auto pass = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir,
                                    std::make_shared<r::InstanceLodHistory>(g->device.handle(),
                                                                            g->allocator));
    ASSERT_OK(pass);
    r::LodSettings fine;
    fine.screen_threshold_1 = 0.0F;
    fine.crossfade_frames = 4;
    r::LodSettings coarse = fine;
    coarse.screen_threshold_1 = 4.0F;
    std::uint32_t fading = 0;
    ASSERT_OK(render(*pass, fine, &fading));
    auto mid = render(*pass, coarse, &fading);
    ASSERT_OK(mid);
    EXPECT_GT(fading, 0U) << "the switch must crossfade";

    // The leaf drop is active: without a season every box pixel is a leaf;
    // in summer at density 0.5 some of them are dropped (the cells are in
    // object space, so a unit box has few and the kept share is noisy).
    auto unseasoned = render(*plain, off, nullptr, std::nullopt);
    ASSERT_OK(unseasoned);
    const auto leaves_in = [](const quat::test::HostImage& img) {
        std::size_t n = 0;
        for (std::size_t i = 0; i + 3 < img.bytes.size(); i += 4) {
            n += img.bytes[i + 1] > 2 * img.bytes[i] ? 1U : 0U;
        }
        return n;
    };
    const std::size_t all = leaves_in(*unseasoned);
    const std::size_t kept = leaves_in(*reference);
    ASSERT_GT(all, 2000U);
    EXPECT_GT(kept, all / 10);
    EXPECT_LT(kept, 19 * all / 20);
    EXPECT_EQ(reference->bytes, mid->bytes) << "the crossfade changed the seasonal coverage";
}

// Grass drawn after the GBuffer must not depend on its LOD buckets. On
// lavapipe a plain vkCmdDrawIndexedIndirect recorded after a
// vkCmdDrawIndexedIndirectCount inherited that draw's count buffer: an empty
// fading bucket (count 0, the usual case) made the cinematic grass vanish
// (rhi/driver_info.hpp indirect_count_state_is_per_draw).
TEST(GpuInstanceLod, GrassAfterAnEmptyFadingBucketStillDraws) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto box = unit_box(*g, false);
    ASSERT_OK(box);
    add_levels(*box, 3, false);
    auto grey = occ::upload_grey(*g);
    ASSERT_OK(grey);
    // One keyed box up in the sky corner (it never covers the grass).
    r::InstancedDrawList list;
    r::InstancedDraw d;
    d.mesh = &*box;
    d.material = &*grey;
    d.instance_count = 1;
    list.instances.push_back(r::make_instance_data(
        glm::translate(glm::mat4(1.0F), glm::vec3(10.0F, 6.0F, 5.0F))));
    r::set_lod_key(list.instances[0], 0, 1);
    list.draws.push_back(d);

    auto grass = r::GrassPass::create(g->device, g->allocator, g->cache, g->transfer,
                                      g->shader_dir, 1);
    ASSERT_OK(grass);
    constexpr VkExtent2D extent{96, 96};
    r::GrassFrame frame;
    frame.settings.terrain_only = false;
    frame.camera = glm::vec3(0.0F, 1.2F, 0.0F);
    glm::mat4 proj = glm::perspective(glm::radians(70.0F), 1.0F, 0.1F, 200.0F);
    proj[1][1] *= -1.0F;
    frame.cull_view_proj = frame.draw_view_proj =
        proj * glm::lookAt(frame.camera, glm::vec3(10.0F, 0.0F, 0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    frame.time_s = 2.0F;

    // Pixels the grass covers in the lower quarter (the box is far above).
    const auto grass_pixels = [&](const r::LodSettings& lod) -> std::expected<std::size_t, Error> {
        auto mesh = r::MeshPass::create(
            g->device, g->allocator, g->cache, g->transfer, g->shader_dir,
            std::make_shared<r::InstanceLodHistory>(g->device.handle(), g->allocator));
        if (!mesh) return std::unexpected(mesh.error());
        mesh->set_lod(lod, 1, 0);
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = mesh->add_to_graph(graph, extent, frame.draw_view_proj, list);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        auto out = grass->add_to_graph(graph, 0, frame, &*gbuffer, extent);
        if (!out) return std::unexpected(out.error());
        auto img = quat::test::render_to_host(*g, graph, gbuffer->albedo, extent, 4);
        if (!img) return std::unexpected(img.error());
        std::size_t covered = 0;
        for (std::uint32_t y = extent.height * 3 / 4; y < extent.height; ++y) {
            for (std::uint32_t x = 0; x < extent.width; ++x) covered += img->rgba8(x, y).a > 0;
        }
        return covered;
    };
    r::LodSettings off;
    off.enabled = false;
    r::LodSettings fading; // crossfade on: the fading half is drawn (and empty)
    fading.crossfade_frames = 8;
    auto reference = grass_pixels(off);
    ASSERT_OK(reference);
    ASSERT_GT(*reference, static_cast<std::size_t>(extent.width) * (extent.height / 4) / 4)
        << "the grass must cover the ground";
    auto with_lod = grass_pixels(fading);
    ASSERT_OK(with_lod);
    EXPECT_EQ(*with_lod, *reference);
}

} // namespace
