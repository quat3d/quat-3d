// Derivatives through the LOD crossfade (R9.4.2): a fragment the dither
// discards must not take its quad's derivatives with it. A MASK material
// whose coverage depends on the mip its implicit-LOD sample reaches
// (render/mip_alpha_fixture.hpp) mid-crossfade between two identical levels
// draws exactly its no-LOD image: the dither only ever thins one level
// against the other, and the material's sampling and alpha test are the
// same as without LODs. With `discard` lowered to OpKill and the dither
// tested first, quads with a dithered-out fragment sampled arbitrary mips
// and cut holes; every discard now demotes (assets/shaders/lib/demote.slang)
// and runs after the sampling.

#include <cstdint>
#include <expected>
#include <memory>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/asset_manager.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "engine/renderer/instance_lod_history.hpp"
#include "engine/renderer/lod_settings.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "render/mip_alpha_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

using namespace quat::test::cull; // NOLINT(google-build-using-namespace)
namespace ma = quat::test::mip_alpha;

TEST(GpuLodDerivatives, MipDependentMaskKeepsItsCoverageThroughACrossfade) {
    QUAT_REQUIRE_GPU(g);
    if (!g->device.indirect_caps().first_instance) GTEST_SKIP() << "no drawIndirectFirstInstance";
    auto box = unit_box(*g, false);
    ASSERT_OK(box);
    // Two identical levels: the crossfade draws the same triangles twice.
    box->lod_count = 2;
    box->lods = {asset::SubMeshLod{box->submeshes[0].index_offset, box->submeshes[0].index_count}};
    asset::AssetManager assets;
    auto material = ma::mip_cut_material(*g, assets);
    ASSERT_OK(material);

    // A row of boxes about one texel per pixel at 320x240: mip 0 / 1.
    r::InstancedDrawList list;
    r::InstancedDraw d;
    d.mesh = &*box;
    d.material = &*material;
    for (int i = 0; i < 9; ++i) {
        const glm::vec3 p(static_cast<float>(i % 3) * 2.2F - 2.2F, 1.0F,
                          -1.0F - static_cast<float>(i / 3) * 2.2F);
        glm::mat4 m = glm::translate(glm::mat4(1.0F), p);
        m = glm::rotate(m, 0.4F * static_cast<float>(i), glm::vec3(0.0F, 1.0F, 0.0F));
        list.instances.push_back(r::make_instance_data(glm::scale(m, glm::vec3(1.8F))));
        r::set_lod_key(list.instances.back(), static_cast<std::uint32_t>(i), 3);
    }
    d.instance_count = static_cast<std::uint32_t>(list.instances.size());
    list.draws.push_back(d);
    constexpr VkExtent2D extent{320, 240};
    const occ::Camera cam = occ::look_at({0.0F, 3.0F, 4.0F}, {0.0F, 0.5F, -3.0F}, 60.0F,
                                         4.0F / 3.0F, 0.1F, 100.0F);

    std::uint32_t frame_number = 0;
    const auto render = [&](r::MeshPass& pass, const r::LodSettings& settings,
                            std::uint32_t* fading) -> std::expected<quat::test::HostImage, Error> {
        pass.set_lod(settings, static_cast<std::uint32_t>(list.instances.size()), frame_number++);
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
    std::size_t covered = 0;
    for (std::size_t i = 3; i < reference->bytes.size(); i += 4) covered += reference->bytes[i] > 0;
    ASSERT_GT(covered, 4000U) << "the boxes should sample mips 0-1 and stay covered";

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
    for (int frame = 0; frame < 3; ++frame) { // every step of the 4-frame fade
        auto mid = render(*pass, coarse, &fading);
        ASSERT_OK(mid);
        ASSERT_GT(fading, 0U) << "frame " << frame << " must still crossfade";
        std::size_t differ = 0;
        for (std::size_t i = 0; i < mid->bytes.size(); i += 4) {
            differ += (mid->bytes[i + 3] > 0) != (reference->bytes[i + 3] > 0) ? 1U : 0U;
        }
        EXPECT_EQ(differ, 0U) << "frame " << frame << ": the crossfade changed the coverage";
        EXPECT_EQ(mid->bytes, reference->bytes) << "frame " << frame;
    }
}

} // namespace
