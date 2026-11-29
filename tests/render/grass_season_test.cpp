// SeasonalGrass (R25.2): the field's dryness and spring freshness from the
// scene's season weights (CPU), and on the GPU autumn blades dried toward
// straw and spring growth a fresher green than the field's own colours.

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/grass.hpp"
#include "engine/renderer/grass_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/season.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;

[[nodiscard]] std::array<float, 4> weights_at(double phase) {
    return engine::scene::season_weights(phase);
}

TEST(GrassSeason, LookBlendsTheSeasonDryness) {
    const r::GrassSettings s; // dryness 0, 0, 0.7, 0.85; freshness 0.3
    const r::GrassSeasonLook spring = r::grass_season_look(s, weights_at(0.125));
    EXPECT_NEAR(spring.dryness, 0.0F, 1e-6F);
    EXPECT_NEAR(spring.freshness, s.spring_freshness, 1e-6F);
    const r::GrassSeasonLook autumn = r::grass_season_look(s, weights_at(0.625));
    EXPECT_NEAR(autumn.dryness, s.season_dryness[2], 1e-6F);
    EXPECT_NEAR(autumn.freshness, 0.0F, 1e-6F);
    const r::GrassSeasonLook late_summer = r::grass_season_look(s, weights_at(0.5));
    EXPECT_NEAR(late_summer.dryness, 0.5F * (s.season_dryness[1] + s.season_dryness[2]), 1e-5F);
    // Garbage weights cannot leave [0, 1].
    const r::GrassSeasonLook junk = r::grass_season_look(s, {NAN, 5.0F, -1.0F, INFINITY});
    EXPECT_GE(junk.dryness, 0.0F);
    EXPECT_LE(junk.dryness, 1.0F);
    EXPECT_GE(junk.freshness, 0.0F);
    // Settings are clamped by sanitize too.
    r::GrassSettings bad;
    bad.season_dryness = {-1.0F, 2.0F, NAN, 0.5F};
    bad.spring_freshness = 9.0F;
    const r::GrassSettings clean = r::sanitize(bad);
    EXPECT_EQ(clean.season_dryness, (std::array<float, 4>{0.0F, 1.0F, 0.0F, 0.5F}));
    EXPECT_EQ(clean.spring_freshness, 1.0F);
}

// The season acts through grass v2's own look: more clumps dry, a fresher
// green ramp in spring; midsummer is the field as authored.
TEST(GrassSeason, SeasonalSettingsDryClumpsAndFreshenSpring) {
    const r::GrassSettings s;
    const r::GrassSettings summer = r::grass_seasonal_settings(s, weights_at(0.375));
    EXPECT_EQ(summer.dry_fraction, s.dry_fraction);
    EXPECT_EQ(summer.base_color, s.base_color);
    EXPECT_EQ(summer.tip_color, s.tip_color);
    const r::GrassSettings autumn = r::grass_seasonal_settings(s, weights_at(0.625));
    EXPECT_NEAR(autumn.dry_fraction, s.dry_fraction + (1.0F - s.dry_fraction) * 0.7F, 1e-5F);
    EXPECT_EQ(autumn.base_color, s.base_color);
    const r::GrassSettings winter = r::grass_seasonal_settings(s, weights_at(0.875));
    EXPECT_GT(winter.dry_fraction, autumn.dry_fraction);
    const r::GrassSettings spring = r::grass_seasonal_settings(s, weights_at(0.125));
    EXPECT_EQ(spring.dry_fraction, s.dry_fraction);
    EXPECT_GT(spring.tip_color.g, s.tip_color.g * 1.2F);
    EXPECT_LT(spring.tip_color.r / spring.tip_color.g, s.tip_color.r / s.tip_color.g);
}

glm::mat4 vulkan_perspective(float fov_y, float aspect, float near_z, float far_z) {
    glm::mat4 p = glm::perspective(fov_y, aspect, near_z, far_z);
    p[1][1] *= -1.0F;
    return p;
}

// Mean albedo (linear, 0..1) of the blades covering the lower quarter of a
// view across a flat field, with `weights` as the scene's season.
std::optional<glm::vec3> field_albedo(quat::test::GpuContext& g,
                                      std::optional<std::array<float, 4>> weights) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    EXPECT_TRUE(mesh.has_value());
    auto pass = r::GrassPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir, 2);
    EXPECT_TRUE(pass.has_value());
    if (!mesh || !pass) return std::nullopt;

    constexpr VkExtent2D extent{128, 128};
    r::GrassFrame frame;
    frame.settings.terrain_only = false;
    frame.settings.seed = 5;
    frame.camera = glm::vec3(0.0F, 1.2F, 0.0F);
    const glm::mat4 view = glm::lookAt(frame.camera, glm::vec3(10.0F, 0.0F, 0.0F),
                                       glm::vec3(0.0F, 1.0F, 0.0F));
    frame.cull_view_proj = vulkan_perspective(glm::radians(70.0F), 1.0F, 0.1F, 200.0F) * view;
    frame.draw_view_proj = frame.cull_view_proj;
    frame.time_s = 2.0F;
    frame.season_weights = weights;

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto gbuffer = mesh->add_to_graph(graph, extent, frame.draw_view_proj, r::InstancedDrawList{});
    EXPECT_TRUE(gbuffer.has_value());
    if (!gbuffer) return std::nullopt;
    auto grass = pass->add_to_graph(graph, 1, frame, &*gbuffer, extent);
    EXPECT_TRUE(grass.has_value());
    if (!grass) return std::nullopt;
    auto img = quat::test::render_to_host(g, graph, gbuffer->albedo, extent, 4);
    EXPECT_TRUE(img.has_value());
    if (!img) return std::nullopt;

    glm::dvec3 sum(0.0);
    std::size_t n = 0;
    for (std::uint32_t y = extent.height * 3 / 4; y < extent.height; ++y) {
        for (std::uint32_t x = 0; x < extent.width; ++x) {
            const glm::ivec4 c = img->rgba8(x, y);
            if (c.a <= 200) continue;
            sum += glm::dvec3(c.r, c.g, c.b) / 255.0;
            ++n;
        }
    }
    EXPECT_GT(n, std::size_t{extent.width} * extent.height / 8) << "the field covers the ground";
    if (n == 0) return std::nullopt;
    return glm::vec3(sum / static_cast<double>(n));
}

TEST(GpuGrassSeason, AutumnDriesTowardStrawAndSpringIsFresher) {
    QUAT_REQUIRE_GPU(g);
    const auto own = field_albedo(*g, std::nullopt);
    const auto summer = field_albedo(*g, weights_at(0.375));
    const auto autumn = field_albedo(*g, weights_at(0.625));
    const auto spring = field_albedo(*g, weights_at(0.125));
    ASSERT_TRUE(own && summer && autumn && spring);
    // Grass v2 dries whole clumps toward dry_color: the field's own share is
    // 15 %, autumn's 75 %. Green fields: green leads red; dried ones: red
    // catches up with green.
    const auto rg = [](const glm::vec3& c) { return c.r / c.g; };
    EXPECT_GT(own->g, 1.1F * own->r);
    EXPECT_NEAR(rg(*summer), rg(*own), 0.02F) << "midsummer is the field as authored";
    EXPECT_GT(autumn->r, 0.85F * autumn->g) << "autumn fields are dry";
    EXPECT_GT(rg(*autumn), 1.15F * rg(*own));
    // Spring growth: a brighter, fresher green than the field's own colours.
    EXPECT_GT(spring->g, 1.12F * own->g);
    EXPECT_LT(rg(*spring), rg(*own));
}

} // namespace
