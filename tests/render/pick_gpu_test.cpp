// The GPU pick pass (render.pick, #333): which instance a pixel shows, the
// point and the normal, through the same culled instances and alpha tests as
// the GBuffer (a fully cut-out MASK quad in front of a cube is not picked),
// for a point and for a rectangle (G21.1's box selection shape). Rendered on
// the GPU and read back.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <functional>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/pick.hpp"
#include "engine/renderer/pick_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "engine/scene/primitives.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

using namespace engine;

constexpr VkExtent2D kExtent{128, 128};
const glm::vec3 kEye{0.0F, 0.0F, 5.0F};

// Orthographic camera on +Z looking at the origin, 8x8 world units in view.
glm::mat4 ortho_view_proj() {
    glm::mat4 proj = glm::ortho(-4.0F, 4.0F, -4.0F, 4.0F, 0.1F, 20.0F);
    proj[1][1] *= -1.0F; // Vulkan clip space is y-down
    return proj * glm::lookAt(kEye, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
}

// The normalised viewport position of a world point.
glm::vec2 viewport_of(const glm::mat4& view_proj, const glm::vec3& world) {
    const glm::vec4 clip = view_proj * glm::vec4(world, 1.0F);
    return glm::vec2(clip) / clip.w * 0.5F + 0.5F;
}

std::expected<void, core::Error> submit(const rhi::Device& device, rhi::RenderGraph& graph) {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = device.queue_families().graphics;
    if (vkCreateCommandPool(device.handle(), &pool_info, nullptr, &pool) != VK_SUCCESS) {
        return std::unexpected(core::Error{"pick test: vkCreateCommandPool failed"});
    }
    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(device.handle(), &alloc, &cmd);
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &begin);
    graph.execute(cmd);
    vkEndCommandBuffer(cmd);
    VkCommandBufferSubmitInfo cmd_info{};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmd_info.commandBuffer = cmd;
    VkSubmitInfo2 info{};
    info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    info.commandBufferInfoCount = 1;
    info.pCommandBufferInfos = &cmd_info;
    const VkResult r = vkQueueSubmit2(device.graphics_queue(), 1, &info, VK_NULL_HANDLE);
    if (r == VK_SUCCESS) vkQueueWaitIdle(device.graphics_queue());
    vkDestroyCommandPool(device.handle(), pool, nullptr);
    if (r != VK_SUCCESS) return std::unexpected(core::Error{"pick test: vkQueueSubmit2 failed"});
    return {};
}

struct Scene {
    asset::MeshAsset     cube;
    asset::MeshAsset     quad;
    asset::MaterialAsset solid;
    asset::MaterialAsset cut_out; // MASK, alpha below the cutoff everywhere
};

// Four cubes (objects 10..13) along x, and a cut-out quad (object 99) in
// front of cube 11.
const std::array<glm::vec3, 4> kCentres{glm::vec3(-3.0F, 0.0F, 0.0F), glm::vec3(-1.0F, 0.0F, 0.0F),
                                        glm::vec3(1.0F, 0.0F, 0.0F), glm::vec3(3.0F, 0.0F, 0.0F)};

std::vector<renderer::DrawItem> draw_items(const Scene& s) {
    std::vector<renderer::DrawItem> items;
    for (std::size_t i = 0; i < kCentres.size(); ++i) {
        renderer::DrawItem item{&s.cube, &s.solid, glm::translate(glm::mat4(1.0F), kCentres[i])};
        item.pick.object = 10 + static_cast<std::uint32_t>(i);
        items.push_back(item);
    }
    // The plane (XZ, +Y) turned to face the camera, 1 m in front of cube 11.
    renderer::DrawItem quad{&s.quad, &s.cut_out,
                            glm::translate(glm::mat4(1.0F), kCentres[1] + glm::vec3(0.0F, 0.0F, 1.5F)) *
                                glm::rotate(glm::mat4(1.0F), glm::radians(90.0F),
                                            glm::vec3(1.0F, 0.0F, 0.0F))};
    quad.pick.object = 99;
    items.push_back(quad);
    return items;
}

class GpuPick : public ::testing::Test {
protected:
    // Renders the GBuffer and the pick of `region`, returning the readback.
    void pick(quat::test::GpuContext& g, const Scene& s, const renderer::PickRegion& region,
              std::vector<renderer::PickTexel>& texels, renderer::InstancedDrawList& list) {
        pick_items(g, draw_items(s), ortho_view_proj(), region, texels, list);
    }

    // The same for any draw items and camera.
    // `edit`, when set, changes the list once the graph exists.
    void pick_items(quat::test::GpuContext& g, const std::vector<renderer::DrawItem>& items,
                    const glm::mat4& view_proj, const renderer::PickRegion& region,
                    std::vector<renderer::PickTexel>& texels, renderer::InstancedDrawList& list,
                    const std::function<void(renderer::InstancedDrawList&, rhi::RenderGraph&)>& edit = {}) {
        list = renderer::batch_draws(items, /*with_owners=*/true);
        auto mesh_pass = renderer::MeshPass::create(g.device, g.allocator, g.cache, g.transfer,
                                                    g.shader_dir);
        ASSERT_OK(mesh_pass);
        const VkExtent2D extent{region.width, region.height};
        auto readback = g.allocator.create_buffer(
            renderer::pick_readback_bytes(extent), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
        ASSERT_OK(readback);

        pick_vp = renderer::pick_view_proj(view_proj, kExtent.width, kExtent.height, region);
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        if (edit) edit(list, graph);
        ASSERT_OK(mesh_pass->add_to_graph(graph, kExtent, view_proj, list));
        const renderer::PickTargets targets = renderer::add_pick_targets(graph, extent);
        ASSERT_OK(mesh_pass->add_pick_to_graph(graph, targets, pick_vp));
        renderer::add_pick_readback(graph, targets, readback->handle());
        ASSERT_OK(graph.compile());
        ASSERT_OK(submit(g.device, graph));
        ASSERT_OK(readback->invalidate_mapped());
        texels.clear();
        for (std::uint32_t y = 0; y < extent.height; ++y) {
            for (std::uint32_t x = 0; x < extent.width; ++x) {
                texels.push_back(renderer::read_pick_texel(readback->mapped(), extent, x, y));
            }
        }
    }

    std::expected<Scene, core::Error> make_scene(quat::test::GpuContext& g) {
        Scene s;
        auto cube = scene::upload_mesh(scene::make_cube_data(), g.allocator, g.transfer);
        if (!cube) return std::unexpected(cube.error());
        auto quad = scene::upload_mesh(scene::make_plane_data(1.5F), g.allocator, g.transfer);
        if (!quad) return std::unexpected(quad.error());
        asset::PbrMaterialParams solid;
        auto m = asset::upload_material(solid, asset::MaterialTextures{}, g.allocator, g.transfer);
        if (!m) return std::unexpected(m.error());
        asset::PbrMaterialParams cut;
        cut.base_color_factor = {1.0F, 1.0F, 1.0F, 0.1F};
        cut.alpha_cutoff = 0.5F;
        cut.flags |= asset::material_alpha_mask;
        auto c = asset::upload_material(cut, asset::MaterialTextures{}, g.allocator, g.transfer);
        if (!c) return std::unexpected(c.error());
        s.cube = std::move(*cube);
        s.quad = std::move(*quad);
        s.solid = std::move(*m);
        s.cut_out = std::move(*c);
        return s;
    }

    glm::mat4 pick_vp{1.0F};
};

TEST_F(GpuPick, ReportsTheInstanceThePointAndTheNormal) {
    QUAT_REQUIRE_GPU(g);
    auto s = make_scene(*g);
    ASSERT_OK(s);
    const glm::mat4 view_proj = ortho_view_proj();
    for (std::size_t i = 0; i < kCentres.size(); ++i) {
        // A point on the cube's front face, off its centre.
        const glm::vec3 target = kCentres[i] + glm::vec3(0.2F, 0.1F, 0.5F);
        const glm::vec2 uv = viewport_of(view_proj, target);
        const renderer::PickRegion region =
            renderer::pick_pixel(uv.x, uv.y, kExtent.width, kExtent.height);
        std::vector<renderer::PickTexel> texels;
        renderer::InstancedDrawList list;
        pick(*g, *s, region, texels, list);
        ASSERT_EQ(texels.size(), 1U);
        const auto hit = renderer::decode_pick_texel(texels[0], 0, 0, 1, 1, pick_vp, kEye);
        ASSERT_TRUE(hit.has_value()) << "cube " << i << " not picked";
        ASSERT_GE(hit->id, 1U);
        ASSERT_LE(hit->id, list.owners.size());
        // Cube 11 is behind the cut-out quad: the quad is not what the view shows.
        EXPECT_EQ(list.owners[hit->id - 1].object, 10 + i);
        EXPECT_NEAR(hit->point.z, 0.5F, 0.02F) << "the front face";
        EXPECT_NEAR(hit->point.x, target.x, 8.0F / 128.0F); // within a pixel
        EXPECT_NEAR(hit->normal.z, 1.0F, 1e-3F);
        EXPECT_NEAR(hit->distance, glm::length(target - kEye), 0.1F);
    }
    // Between the cubes: nothing.
    const glm::vec2 gap = viewport_of(view_proj, glm::vec3(0.0F, 0.0F, 0.0F));
    std::vector<renderer::PickTexel> texels;
    renderer::InstancedDrawList list;
    pick(*g, *s, renderer::pick_pixel(gap.x, gap.y, kExtent.width, kExtent.height), texels, list);
    ASSERT_EQ(texels.size(), 1U);
    EXPECT_EQ(texels[0].id, renderer::pick_id_none);
    EXPECT_FALSE(renderer::decode_pick_texel(texels[0], 0, 0, 1, 1, pick_vp, kEye).has_value());
}

// Kilometres from the origin (the vista and RTS worlds): the point is exact to
// a centimetre at 60 m, where unprojecting the float depth through a float
// inverse was off by decimetres.
TEST_F(GpuPick, StaysExactFarFromTheOrigin) {
    QUAT_REQUIRE_GPU(g);
    auto s = make_scene(*g);
    ASSERT_OK(s);
    const glm::vec3 eye(4000.0F, 250.0F, -3000.0F);
    const glm::vec3 centre(4030.0F, 210.0F, -3045.0F); // ~ 60 m away
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 1.0F, 0.1F, 20000.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 view_proj = proj * glm::lookAt(eye, centre, glm::vec3(0.0F, 1.0F, 0.0F));
    // A large cube (scaled 4x) facing the camera; pick a point on it.
    renderer::DrawItem item{&s->cube, &s->solid,
                            glm::translate(glm::mat4(1.0F), centre) * glm::scale(glm::mat4(1.0F), glm::vec3(4.0F))};
    item.pick.object = 42;
    const std::vector<renderer::DrawItem> items{item};
    const renderer::PickRegion region = renderer::pick_pixel(0.5F, 0.5F, kExtent.width, kExtent.height);
    std::vector<renderer::PickTexel> texels;
    renderer::InstancedDrawList list;
    pick_items(*g, items, view_proj, region, texels, list);
    ASSERT_EQ(texels.size(), 1U);
    const auto hit = renderer::decode_pick_texel(texels[0], 0, 0, 1, 1, pick_vp, eye);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(list.owners[hit->id - 1].object, 42U);
    // The exact surface point along the pixel's ray: intersect the ray from
    // the eye through the pixel centre with the cube (axis-aligned, half
    // size 2) analytically, in double.
    const glm::dmat4 inv = glm::inverse(glm::dmat4(pick_vp));
    const glm::dvec4 far_h = inv * glm::dvec4(0.0, 0.0, 1.0, 1.0);
    const glm::dvec3 origin(eye);
    const glm::dvec3 dir = glm::normalize(glm::dvec3(far_h) / far_h.w - origin);
    const glm::dvec3 lo = glm::dvec3(centre) - 2.0;
    const glm::dvec3 hi = glm::dvec3(centre) + 2.0;
    double t_enter = 0.0;
    double t_exit = 1e30;
    for (int a = 0; a < 3; ++a) {
        const double t1 = (lo[a] - origin[a]) / dir[a];
        const double t2 = (hi[a] - origin[a]) / dir[a];
        t_enter = std::max(t_enter, std::min(t1, t2));
        t_exit = std::min(t_exit, std::max(t1, t2));
    }
    ASSERT_LT(t_enter, t_exit) << "the ray misses the cube";
    const glm::dvec3 expected = origin + dir * t_enter;
    EXPECT_LT(glm::length(glm::dvec3(hit->point) - expected), 0.01) << "1 cm at 60 m, 5 km out";
    EXPECT_NEAR(hit->distance, t_enter, 0.01);
}

TEST_F(GpuPick, ARectangleReportsEveryVisibleInstance) {
    QUAT_REQUIRE_GPU(g);
    auto s = make_scene(*g);
    ASSERT_OK(s);
    // The left half of the view: cubes 10 and 11 (and the cut-out quad, which
    // covers nothing).
    const renderer::PickRegion region{0, 32, 64, 64};
    std::vector<renderer::PickTexel> texels;
    renderer::InstancedDrawList list;
    pick(*g, *s, region, texels, list);
    ASSERT_EQ(texels.size(), 64U * 64U);
    std::vector<std::uint32_t> ids;
    for (const renderer::PickTexel& t : texels) ids.push_back(t.id);
    bool truncated = false;
    const std::vector<std::uint32_t> distinct = renderer::distinct_pick_ids(ids, 16, truncated);
    EXPECT_FALSE(truncated);
    std::vector<std::uint32_t> objects;
    for (const std::uint32_t id : distinct) {
        ASSERT_LE(id, list.owners.size());
        objects.push_back(list.owners[id - 1].object);
    }
    std::sort(objects.begin(), objects.end());
    EXPECT_EQ(objects, (std::vector<std::uint32_t>{10, 11}));
}

// R14.4: GPU-sourced draws are picked too. Their records sit in a GPU array
// with no owners, so their ids follow the list's: owners + record + 1, which
// the application resolves through its arena snapshot (gpu_pick.hpp).
TEST_F(GpuPick, GpuSourcedDrawsArePickedPastTheOwners) {
    QUAT_REQUIRE_GPU(g);
    auto s = make_scene(*g);
    ASSERT_OK(s);
    const glm::mat4 view_proj = ortho_view_proj();
    // Cubes 12 and 13 (draw 0's last two instances) move to records 37 and 5
    // of a GPU array; draw 0 keeps cubes 10 and 11.
    std::vector<renderer::InstanceData> records(64, renderer::make_instance_data(glm::mat4(0.0F)));
    records[37] = renderer::make_instance_data(glm::translate(glm::mat4(1.0F), kCentres[2]));
    records[5] = renderer::make_instance_data(glm::translate(glm::mat4(1.0F), kCentres[3]));
    auto buffer = g->allocator.create_buffer(
        records.size() * sizeof(renderer::InstanceData),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    ASSERT_OK(buffer);
    std::memcpy(buffer->mapped(), records.data(), records.size() * sizeof(renderer::InstanceData));
    ASSERT_OK(buffer->flush());
    const auto to_gpu = [&](renderer::InstancedDrawList& list, rhi::RenderGraph& graph) {
        list.gpu.address = rhi::buffer_device_address(g->device.handle(), *buffer);
        list.gpu.bytes = buffer->size();
        list.gpu.handle = graph.import_buffer("test_gpu_instances", buffer->handle(), buffer->size());
        renderer::InstancedDraw copy = list.draws[0];
        list.draws[0].instance_count = 2;
        const std::array<renderer::InstanceRun, 2> runs{{{37, 1}, {5, 1}}};
        ASSERT_TRUE(renderer::append_gpu_draw(list, copy, runs));
    };
    for (std::size_t i = 0; i < kCentres.size(); ++i) {
        const glm::vec2 uv = viewport_of(view_proj, kCentres[i] + glm::vec3(0.2F, 0.1F, 0.5F));
        std::vector<renderer::PickTexel> texels;
        renderer::InstancedDrawList list;
        pick_items(*g, draw_items(*s), view_proj, renderer::pick_pixel(uv.x, uv.y, kExtent.width, kExtent.height),
                   texels, list, to_gpu);
        ASSERT_EQ(texels.size(), 1U);
        const auto hit = renderer::decode_pick_texel(texels[0], 0, 0, 1, 1, pick_vp, kEye);
        ASSERT_TRUE(hit.has_value()) << "cube " << i << " not picked";
        const std::size_t owners = list.owners.size();
        if (i == 0) {
            EXPECT_EQ(list.owners[hit->id - 1].object, 10U);
        } else if (i == 2) {
            EXPECT_EQ(hit->id, owners + 37 + 1) << "cube 12: record 37";
        } else if (i == 3) {
            EXPECT_EQ(hit->id, owners + 5 + 1) << "cube 13: record 5";
        }
        EXPECT_NEAR(hit->normal.z, 1.0F, 1e-3F);
    }
}

} // namespace
