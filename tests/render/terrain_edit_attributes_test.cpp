// Terrain edits (G19.1) and the layered material's attributes (R26.1, review
// of #150): an edit re-uploads the tile through TerrainPass::set_tile, which
// re-bakes its curvature / flow (and its neighbours'), so a channel carved
// into a slope collects water along it and is concave across it, instead of
// keeping the stale bake of the ground before the edit.

#include <algorithm>
#include <cstdint>
#include <expected>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/terrain/edits.hpp"
#include "engine/terrain/heightmap.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace t = engine::terrain;
using engine::core::Error;
using quat::test::HostImage;

constexpr std::uint32_t k_res = 129;
constexpr float k_size = 256.0F;

// A plain slope falling toward +z: no gullies, flow spread evenly.
t::Heightmap slope_map() {
    t::Heightmap m;
    m.resolution = k_res;
    m.tile_size_m = k_size;
    m.heights.resize(static_cast<std::size_t>(k_res) * k_res);
    const float texel_m = k_size / static_cast<float>(k_res - 1);
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            m.heights[z * k_res + x] = 60.0F - 0.2F * static_cast<float>(z) * texel_m;
        }
    }
    m.base_heights = m.heights;
    m.min_height = m.heights.back();
    m.max_height = m.heights.front();
    return m;
}

// The slope with a channel lowered down its fall line through the centre
// (terrain-local x = 0), as a `lower` capsule stamp carves a ditch.
t::Heightmap carved_map() {
    t::Heightmap m = slope_map();
    t::TerrainStamp ditch;
    ditch.id = 1;
    ditch.shape = t::StampShape::capsule;
    ditch.points = {{0.0F, -100.0F}, {0.0F, 100.0F}};
    ditch.radius = 4.0F;
    ditch.falloff = 6.0F;
    ditch.op = t::StampOp::lower;
    ditch.amount = 3.0F;
    const std::vector<t::TerrainStamp> stamps{ditch};
    const t::TileFrame frame{{0, 0}, k_res, k_size};
    (void)t::apply_edits(m, frame, stamps);
    m.min_height = m.max_height = m.heights.front();
    for (const float h : m.heights) {
        m.min_height = std::min(m.min_height, h);
        m.max_height = std::max(m.max_height, h);
    }
    return m;
}

// Sets tile (0,0) to `map`, runs one frame (which bakes its attributes) and
// reads them back.
std::expected<HostImage, Error> baked_attributes(quat::test::GpuContext& g, r::MeshPass& mesh,
                                                 r::TerrainPass& pass, const t::Heightmap& map) {
    if (auto set = pass.set_tile(glm::ivec2(0, 0), map, g.transfer); !set) {
        return std::unexpected(set.error());
    }
    pass.tick(1.0F / 60.0F);
    constexpr VkExtent2D extent{64, 64};
    const glm::vec3 eye(0.0F, 200.0F, 0.0F);
    const glm::mat4 view = glm::lookAt(eye, glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 1000.0F);
    proj[1][1] *= -1.0F;
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto targets = mesh.add_to_graph(graph, extent, proj * view, r::InstancedDrawList{});
    if (!targets) return std::unexpected(targets.error());
    pass.add_to_graph(graph, *targets, extent, proj * view, eye, glm::vec3(0.0F), 1000.0F);
    const auto attr = pass.tile_attributes(glm::ivec2(0, 0));
    if (!attr) return std::unexpected(Error{"tile (0,0) has no attributes"});
    const rhi::ResourceHandle handle = graph.import_image(
        "attributes", attr->image->handle(), attr->view->handle(), VK_FORMAT_R8G8B8A8_UNORM,
        {attr->resolution, attr->resolution}, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    return quat::test::render_to_host(g, graph, handle, {attr->resolution, attr->resolution}, 4);
}

float concavity(const HostImage& img, std::uint32_t x, std::uint32_t z) {
    return static_cast<float>(img.rgba8(x, z).r) / 255.0F * 2.0F - 1.0F;
}
float flow(const HostImage& img, std::uint32_t x, std::uint32_t z) {
    return static_cast<float>(img.rgba8(x, z).g) / 255.0F;
}

} // namespace

TEST(GpuTerrainMaterial, CarvedChannelIsRebakedWithFlowAlongIt) {
    QUAT_REQUIRE_GPU(g);
    auto mesh = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh);
    auto pass = r::TerrainPass::create(g->device, g->allocator, g->cache, g->transfer,
                                       g->shader_dir);
    ASSERT_OK(pass);
    auto before = baked_attributes(*g, *mesh, *pass, slope_map());
    ASSERT_OK(before);
    // The edit reaches the pass the way G19.1 delivers it: the same tile,
    // set again with its edited heights.
    auto after = baked_attributes(*g, *mesh, *pass, carved_map());
    ASSERT_OK(after);

    constexpr std::uint32_t centre = (k_res - 1) / 2; // terrain-local x = 0
    constexpr std::uint32_t aside = centre + 24;      // 48 m off the channel
    int wetter = 0;
    int checked = 0;
    // Down the lower half of the channel, where its catchment has grown.
    for (std::uint32_t z = centre; z < k_res - 12; z += 4) {
        ++checked;
        if (flow(*after, centre, z) > flow(*before, centre, z) + 0.15F &&
            flow(*after, centre, z) > flow(*after, aside, z) + 0.15F) {
            ++wetter;
        }
        EXPECT_GT(concavity(*after, centre, z), concavity(*before, centre, z) + 0.1F) << z;
    }
    EXPECT_EQ(wetter, checked) << "the carved channel keeps the stale (pre-edit) flow";
}
