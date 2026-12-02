// The pick math (render.pick, #333; engine/renderer/pick.hpp): the pixel
// under a viewport point, the crop projection that renders a region of the
// view into the pick target, the readback decode, and distinct ids for a
// rectangle. CPU only.

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/pick.hpp"

namespace {

namespace r = engine::renderer;

glm::mat4 perspective_view_proj() {
    glm::mat4 proj = glm::perspective(glm::radians(60.0F), 16.0F / 9.0F, 0.1F, 500.0F);
    proj[1][1] *= -1.0F;
    return proj * glm::lookAt(glm::vec3(2.0F, 3.0F, 10.0F), glm::vec3(0.0F, 1.0F, 0.0F),
                              glm::vec3(0.0F, 1.0F, 0.0F));
}

TEST(PickMath, PixelUnderAViewportPoint) {
    const r::PickRegion p = r::pick_pixel(0.5F, 0.25F, 1920, 1080);
    EXPECT_EQ(p.x, 960U);
    EXPECT_EQ(p.y, 270U);
    EXPECT_EQ(p.width, 1U);
    EXPECT_EQ(p.height, 1U);
    // The edges clamp inside the view.
    const r::PickRegion edge = r::pick_pixel(1.0F, 1.0F, 1920, 1080);
    EXPECT_EQ(edge.x, 1919U);
    EXPECT_EQ(edge.y, 1079U);
    const r::PickRegion outside = r::pick_pixel(-2.0F, 5.0F, 64, 64);
    EXPECT_EQ(outside.x, 0U);
    EXPECT_EQ(outside.y, 63U);
}

// The pick target's texel centres sample exactly the scene points of the
// view's pixel centres in the region, at the same depth.
TEST(PickMath, TheCropMapsTheRegionOntoTheTarget) {
    const glm::mat4 vp = perspective_view_proj();
    const std::uint32_t w = 1920;
    const std::uint32_t h = 1080;
    const r::PickRegion region{700, 400, 8, 4};
    const glm::mat4 pick_vp = r::pick_view_proj(vp, w, h, region);
    for (const glm::vec3 world : {glm::vec3(0.3F, 1.2F, 0.5F), glm::vec3(-1.0F, 0.5F, -3.0F)}) {
        const glm::vec4 view_clip = vp * glm::vec4(world, 1.0F);
        const glm::vec4 pick_clip = pick_vp * glm::vec4(world, 1.0F);
        const glm::vec3 view_ndc = glm::vec3(view_clip) / view_clip.w;
        const glm::vec3 pick_ndc = glm::vec3(pick_clip) / pick_clip.w;
        EXPECT_NEAR(pick_ndc.z, view_ndc.z, 1e-6F) << "depth is unchanged";
        // View pixel -> region texel.
        const float vx = (view_ndc.x * 0.5F + 0.5F) * static_cast<float>(w) - static_cast<float>(region.x);
        const float vy = (view_ndc.y * 0.5F + 0.5F) * static_cast<float>(h) - static_cast<float>(region.y);
        EXPECT_NEAR((pick_ndc.x * 0.5F + 0.5F) * static_cast<float>(region.width), vx, 1e-2F);
        EXPECT_NEAR((pick_ndc.y * 0.5F + 0.5F) * static_cast<float>(region.height), vy, 1e-2F);
    }
}

TEST(PickMath, DecodesTheWorldPointOfATexel) {
    const glm::mat4 vp = perspective_view_proj();
    const glm::vec3 eye(2.0F, 3.0F, 10.0F);
    const glm::vec3 world(0.4F, 1.1F, 0.2F);
    const glm::vec4 clip = vp * glm::vec4(world, 1.0F);
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    const r::PickRegion region = r::pick_pixel(ndc.x * 0.5F + 0.5F, ndc.y * 0.5F + 0.5F, 1280, 720);
    const glm::mat4 pick_vp = r::pick_view_proj(vp, 1280, 720, region);
    r::PickTexel texel;
    texel.id = 7;
    texel.depth = ndc.z;
    texel.normal = glm::vec4(0.0F, 2.0F, 0.0F, 1.0F);
    const auto hit = r::decode_pick_texel(texel, 0, 0, 1, 1, pick_vp, eye);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->id, 7U);
    // The texel centre is the pixel centre, within half a pixel of the point.
    EXPECT_NEAR(glm::length(hit->point - world), 0.0F, 0.02F);
    EXPECT_NEAR(hit->distance, glm::length(world - eye), 0.02F);
    EXPECT_FLOAT_EQ(hit->normal.y, 1.0F); // normalised

    texel.id = r::pick_id_none;
    EXPECT_FALSE(r::decode_pick_texel(texel, 0, 0, 1, 1, pick_vp, eye).has_value());
    texel.id = 3;
    texel.depth = 1.0F; // the far plane: nothing drawn
    EXPECT_FALSE(r::decode_pick_texel(texel, 0, 0, 1, 1, pick_vp, eye).has_value());
}

TEST(PickMath, DistinctIdsAreBounded) {
    const std::vector<std::uint32_t> ids{0, 5, 5, 2, 0, 9, 2, 4};
    bool truncated = true;
    EXPECT_EQ(r::distinct_pick_ids(ids, 8, truncated), (std::vector<std::uint32_t>{5, 2, 9, 4}));
    EXPECT_FALSE(truncated);
    EXPECT_EQ(r::distinct_pick_ids(ids, 2, truncated), (std::vector<std::uint32_t>{5, 2}));
    EXPECT_TRUE(truncated);
}

// The owners stay parallel to the instances through batching and the
// mirrored-instance reorder, so a pick id names the right object.
TEST(PickMath, OwnersFollowTheirInstances) {
    engine::asset::MeshAsset mesh;
    std::vector<r::DrawItem> items;
    for (std::uint32_t i = 0; i < 4; ++i) {
        r::DrawItem item{&mesh, nullptr, glm::scale(glm::mat4(1.0F), glm::vec3(i % 2 == 0 ? -1.0F : 1.0F, 1.0F, 1.0F))};
        item.pick.object = 100 + i;
        items.push_back(item);
    }
    r::InstancedDrawList list = r::batch_draws(items);
    ASSERT_EQ(list.owners.size(), list.instances.size());
    (void)r::partition_mirrored(list);
    for (std::size_t i = 0; i < list.instances.size(); ++i) {
        const bool mirrored = r::is_mirrored(list.instances[i]);
        EXPECT_EQ(mirrored, (list.owners[i].object - 100) % 2 == 0) << "owner moved without its instance";
        EXPECT_EQ(list.owners[i].element, r::PickOwner::none);
    }
}

} // namespace
