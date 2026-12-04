// The forward transparent pass in a closed, roofed room (the gi-room-media
// screenshot's geometry, issue #487): the sun only reaches the room through
// the roof opening and its low beam misses the blended pane entirely, so the
// whole pane takes no direct sun. The pane's shading must therefore be the
// same all over: a band of different brightness across its top (seen in the
// first screenshot of #569) is a defect, not a shadow.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/hiz_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
using engine::core::Error;

constexpr VkExtent2D k_extent{320, 180};
// assets/scenes/gi_room.json: the camera, the sun (direction it travels).
const glm::vec3 k_eye(0.0F, 1.7F, 3.2F);
const glm::vec3 k_target(0.0F, 1.3F, -4.0F);
const glm::vec3 k_to_light = glm::normalize(glm::vec3(0.92F, 0.37F, 0.11F));

struct Piece {
    glm::vec3 centre;
    glm::vec3 size;
};
// gi_room.json's boxes (centre, size), floor to roof.
const std::array<Piece, 11> k_room{{
    {{0.0F, -0.5F, 0.0F}, {60.0F, 1.0F, 60.0F}},    // ground
    {{0.0F, 0.05F, 0.0F}, {10.6F, 0.1F, 8.6F}},     // floor
    {{-5.15F, 2.0F, 0.0F}, {0.3F, 4.0F, 8.6F}},     // red wall
    {{5.15F, 2.0F, 0.0F}, {0.3F, 4.0F, 8.6F}},      // green wall
    {{0.0F, 2.0F, -4.15F}, {10.6F, 4.0F, 0.3F}},    // back wall
    {{0.0F, 2.0F, 4.15F}, {10.6F, 4.0F, 0.3F}},     // front wall
    {{-3.4F, 4.15F, 0.0F}, {3.8F, 0.3F, 8.6F}},     // roof, left
    {{3.4F, 4.15F, 0.0F}, {3.8F, 0.3F, 8.6F}},      // roof, right
    {{0.0F, 4.15F, 2.15F}, {3.0F, 0.3F, 4.3F}},     // roof, front of the opening
    {{0.0F, 4.15F, -3.35F}, {3.0F, 0.3F, 1.9F}},    // roof, behind the opening
    {{-2.2F, 1.1F, -1.8F}, {1.0F, 2.2F, 1.0F}},     // pillar
}};
// The blended pane (#e0a040 at 0.6 alpha), in front of the pillar.
const Piece k_pane{{-1.0F, 1.0F, 0.9F}, {1.2F, 1.4F, 0.04F}};

struct Room {
    r::MeshPass          mesh;
    r::HiZPass           hiz;
    r::ShadowPass        shadow;
    r::LightingPass      lighting;
    r::TransparentPass   transparent;
    std::vector<asset::MeshAsset> boxes;
    asset::MeshAsset     pane;
    asset::MaterialAsset grey;
    asset::MaterialAsset orange;
    occ::Camera          cam;
};

[[nodiscard]] std::expected<asset::MeshAsset, Error>
box_of(quat::test::GpuContext& g, const Piece& p) {
    return occ::upload_box(g, p.centre - 0.5F * p.size, p.centre + 0.5F * p.size);
}

[[nodiscard]] std::expected<Room, Error> make_room(quat::test::GpuContext& g) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    auto hiz = r::HiZPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!hiz) return std::unexpected(hiz.error());
    auto shadow = r::ShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir, nullptr);
    if (!shadow) return std::unexpected(shadow.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());
    auto transparent =
        r::TransparentPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!transparent) return std::unexpected(transparent.error());
    std::vector<asset::MeshAsset> boxes;
    for (const Piece& p : k_room) {
        auto b = box_of(g, p);
        if (!b) return std::unexpected(b.error());
        boxes.push_back(std::move(*b));
    }
    auto pane = box_of(g, k_pane);
    if (!pane) return std::unexpected(pane.error());
    auto grey = occ::upload_grey(g, 0.8F);
    if (!grey) return std::unexpected(grey.error());
    asset::PbrMaterialParams p;
    p.base_color_factor = {0.745F, 0.352F, 0.051F, 0.6F};
    p.roughness_factor = 0.6F;
    p.metallic_factor = 0.0F;
    p.flags = asset::material_blend;
    auto orange = asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!orange) return std::unexpected(orange.error());
    return Room{std::move(*mesh),      std::move(*hiz),     std::move(*shadow),
                std::move(*lighting),  std::move(*transparent), std::move(boxes),
                std::move(*pane),      std::move(*grey),    std::move(*orange),
                occ::look_at(k_eye, k_target, 78.0F, 16.0F / 9.0F, 0.05F, 500.0F)};
}

// The room, lit by the sun, with the pane over it; returns the HDR image.
[[nodiscard]] std::expected<quat::test::HostImage, Error>
render_room(quat::test::GpuContext& g, Room& room, bool sun_shadows) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    std::vector<r::DrawItem> opaque;
    for (const asset::MeshAsset& b : room.boxes) opaque.push_back({&b, &room.grey, glm::mat4(1.0F)});
    std::vector<r::DrawItem> casters = opaque;
    casters.push_back({&room.pane, &room.orange, glm::mat4(1.0F)}); // a translucent caster
    auto gbuffer = room.mesh.add_to_graph(graph, k_extent, room.cam.view_proj, opaque);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    auto hiz = room.hiz.add_to_graph(graph, gbuffer->depth, k_extent);
    if (!hiz) return std::unexpected(hiz.error());
    const r::CsmSettings csm{};
    const r::CsmView view{room.cam.view, room.cam.proj, k_to_light};
    auto shadows = room.shadow.add_to_graph(graph, view, csm, &*hiz, casters);
    if (!shadows) return std::unexpected(shadows.error());
    r::DirectionalLightParams sun;
    sun.direction = glm::vec4(k_to_light, 0.0F);
    sun.color = {1.0F, 0.96F, 0.9F, 3.0F};
    sun.ambient = {0.05F, 0.05F, 0.05F, 0.0F};
    r::LightingOcclusion occlusion;
    occlusion.shadows = *shadows;
    occlusion.csm = csm;
    occlusion.projection = room.cam.proj;
    auto hdr = room.lighting.add_to_graph(graph, *gbuffer, k_extent, sun,
                                          glm::inverse(room.cam.view_proj), room.cam.position,
                                          occlusion);
    if (!hdr) return std::unexpected(hdr.error());
    const r::DrawItem pane{&room.pane, &room.orange, glm::mat4(1.0F)};
    r::ForwardSunShadows forward; // the default: an unshadowed sun
    if (sun_shadows) {
        forward.shadows = *shadows;
        forward.csm = csm;
    }
    auto ok = room.transparent.add_to_graph(graph, *hdr, gbuffer->depth, k_extent,
                                            room.cam.view_proj, sun, room.cam.position,
                                            {&pane, 1}, {}, {}, 1.0F, {}, {}, {}, forward);
    if (!ok) return std::unexpected(ok.error());
    return quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
}

float luma(const glm::vec4& c) { return 0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b; }

// The pane's luminance down its centre column, from just under its top edge
// to just over its bottom.
[[nodiscard]] std::vector<float> pane_column(const quat::test::HostImage& img, const Room& room) {
    const glm::vec3 top = k_pane.centre + glm::vec3(0.0F, 0.5F * k_pane.size.y, 0.0F);
    const glm::vec3 bottom = k_pane.centre - glm::vec3(0.0F, 0.5F * k_pane.size.y, 0.0F);
    const glm::uvec2 p0 = occ::project(room.cam.view_proj, top, k_extent);
    const glm::uvec2 p1 = occ::project(room.cam.view_proj, bottom, k_extent);
    std::vector<float> column;
    for (std::uint32_t y = p0.y + 3; y + 3 < p1.y; ++y) {
        column.push_back(luma(img.rgba16f(p0.x, y)));
    }
    return column;
}

} // namespace

// Without the lookup the pane takes the full sun although the roof hides it
// (#487); with it the pane gets none, and gets none of it anywhere: the
// brightness is the same from its top edge to its bottom (a band across the
// top would be the shadow lookup misbehaving at the pane: its own
// translucent caster, the normal offset or the cascade fit).
TEST(GpuTransparentRoomShadow, PaneUnderTheRoofGetsNoSunAnywhere) {
    QUAT_REQUIRE_GPU(g);
    auto room = make_room(*g);
    ASSERT_OK(room);
    auto lit = render_room(*g, *room, false);
    ASSERT_OK(lit);
    auto shadowed = render_room(*g, *room, true);
    ASSERT_OK(shadowed);
    const std::vector<float> without = pane_column(*lit, *room);
    const std::vector<float> with = pane_column(*shadowed, *room);
    ASSERT_GT(with.size(), 20U);
    ASSERT_EQ(with.size(), without.size());
    const auto [lo, hi] = std::minmax_element(with.begin(), with.end());
    EXPECT_LT(*hi - *lo, 0.02F * *hi) << "the shadowed pane is shaded unevenly";
    const auto sun_lit = std::min_element(without.begin(), without.end());
    EXPECT_GT(*sun_lit, 2.0F * *hi) << "without the lookup the pane takes the sun";
}
