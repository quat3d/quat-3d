// R13.2 in the deferred lighting pass: the rain-occlusion map keeps covered
// ground dry and bare, snow buries faces lower than the snowpack, rain rings
// the puddles, and a lightning flash lights the scene. A flat floor (normal
// +Y) seen from straight above; the "roof" is drawn into the rain-occlusion
// map only, so the camera still sees the floor beneath it. The surface the
// camera sees can be given another height and normal (a step's riser, a wall
// face) while the map keeps the flat floor as the bed.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/rain_occlusion_pass.hpp"
#include "engine/renderer/weather_gbuffer_pass.hpp"
#include "engine/renderer/weather_surfaces.hpp"
#include "engine/rhi/render_graph.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace w = engine::weather;
using engine::core::Error;
using quat::test::HostImage;

constexpr VkExtent2D k_extent{64, 64};
constexpr float      k_half_m = 20.0F;

// Looks straight down at the floor, `half_m` either side of the origin.
[[nodiscard]] glm::mat4 top_down_view_proj(float half_m) {
    glm::mat4 m(0.0F);
    m[0] = {1.0F / half_m, 0.0F, 0.0F, 0.0F};
    m[1] = {0.0F, 0.0F, 0.01F, 0.0F};
    m[2] = {0.0F, 1.0F / half_m, 0.0F, 0.0F};
    m[3] = {0.0F, 0.0F, 0.5F, 1.0F};
    return m;
}

const glm::vec3 k_sun = glm::normalize(glm::vec3(0.3F, 1.0F, 0.2F));

struct Scene {
    r::WeatherSurfaces weather{};
    bool               roof = false;  // covers x < 0 (y = 3 m) in the occlusion map
    float              ripples = 0.0F;
    float              flash = 0.0F;
    glm::vec3          camera{0.0F, 50.0F, 0.0F};
    float              view_half_m = k_half_m; // the view's half-width
    float              surface_y = 0.0F;                  // height of the surface seen
    glm::vec3          surface_normal{0.0F, 1.0F, 0.0F};  // its shading normal
    glm::vec3          sun = k_sun;                       // toward the sun
    // A step's top in the occlusion map (x > 0 at this height; < 0 = none):
    // the path behind a riser that faces -x at x = 0.
    float              step_top_y = -1.0F;
};

[[nodiscard]] std::vector<asset::Vertex> quad(float x0, float x1, float y, float z0, float z1,
                                              glm::vec3 normal = {0.0F, 1.0F, 0.0F}) {
    std::vector<asset::Vertex> v(4);
    v[0].position = {x0, y, z0};
    v[1].position = {x1, y, z0};
    v[2].position = {x1, y, z1};
    v[3].position = {x0, y, z1};
    // A tangent perpendicular to the normal.
    const glm::vec3 t = std::abs(normal.x) > 0.9F ? glm::vec3(0.0F, 0.0F, 1.0F) : glm::vec3(1.0F, 0.0F, 0.0F);
    for (asset::Vertex& p : v) {
        p.normal = normal;
        p.tangent = {glm::normalize(t - normal * glm::dot(t, normal)), 1.0F};
    }
    return v;
}

std::expected<HostImage, Error> render(quat::test::GpuContext& g, const Scene& sc) {
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    const float h = std::max(k_half_m, sc.view_half_m); // the floor fills the view
    const auto floor_verts = quad(-h, h, 0.0F, -h, h);
    auto floor = quat::test::upload_mesh(g, floor_verts, indices);
    if (!floor) return std::unexpected(floor.error());
    const auto roof_verts = quad(-h, 0.0F, 3.0F, -h, h);
    const auto seen_verts = quad(-h, h, sc.surface_y, -h, h, glm::normalize(sc.surface_normal));
    auto seen = quat::test::upload_mesh(g, seen_verts, indices);
    if (!seen) return std::unexpected(seen.error());
    auto roof = quat::test::upload_mesh(g, roof_verts, indices);
    if (!roof) return std::unexpected(roof.error());
    const auto step_verts = quad(0.0F, h, std::max(sc.step_top_y, 0.0F), -h, h);
    auto step = quat::test::upload_mesh(g, step_verts, indices);
    if (!step) return std::unexpected(step.error());
    asset::PbrMaterialParams params;
    params.base_color_factor = {0.5F, 0.5F, 0.5F, 1.0F};
    params.metallic_factor = 0.0F;
    params.roughness_factor = 0.9F;
    auto material = asset::upload_material(params, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!material) return std::unexpected(material.error());
    auto mesh_pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh_pass) return std::unexpected(mesh_pass.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());
    auto wet = r::WeatherGBufferPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!wet) return std::unexpected(wet.error());
    auto occlusion = r::RainOcclusionPass::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!occlusion) return std::unexpected(occlusion.error());

    r::DirectionalLightParams light;
    light.direction = glm::vec4(glm::normalize(sc.sun), 0.0F);
    light.color = {1.0F, 1.0F, 1.0F, 1.0F};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F};
    r::LightingTuning tuning;
    tuning.weather = sc.weather;
    tuning.ibl_intensity = 0.0F;

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    // The map around a camera on the ground at the origin, rain falling straight down.
    const w::RainOcclusionFrame frame = w::rain_occlusion_frame({0.0F, 1.7F, 0.0F}, {0.0F, -1.0F, 0.0F});
    r::InstancedDrawList casters;
    casters.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    casters.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    r::InstancedDraw ground;
    ground.mesh = &*floor;
    ground.instance_count = 1;
    casters.draws.push_back(ground);
    if (sc.roof) {
        r::InstancedDraw d;
        d.mesh = &*roof;
        d.first_instance = 1;
        d.instance_count = 1;
        casters.draws.push_back(d);
    }
    if (sc.step_top_y >= 0.0F) {
        r::InstancedDraw d;
        d.mesh = &*step;
        d.first_instance = 1;
        d.instance_count = 1;
        casters.draws.push_back(d);
    }
    auto map = occlusion->add_to_graph(graph, 0, frame, casters);
    if (!map) return std::unexpected(map.error());
    tuning.precipitation.occlusion = map->depth;
    tuning.precipitation.frame = frame;
    tuning.precipitation.ripples = sc.ripples;
    tuning.precipitation.time_s = 12.3F;
    tuning.precipitation.flash = sc.flash;
    tuning.precipitation.flash_direction = glm::normalize(glm::vec3(-0.5F, 0.6F, 0.2F));

    const glm::mat4 vp = top_down_view_proj(sc.view_half_m);
    const r::DrawItem item{&*seen, &*material, glm::mat4(1.0F)};
    auto targets = mesh_pass->add_to_graph(graph, k_extent, vp, {&item, 1});
    if (!targets) return std::unexpected(targets.error());
    // Wet ground into the GBuffer first, as the frame does (R14.1).
    const r::WeatherGBufferInputs wet_in{.weather = sc.weather,
                                         .precipitation = tuning.precipitation,
                                         .inv_view_proj = glm::inverse(vp),
                                         .camera_pos = sc.camera,
                                         .extent = k_extent};
    auto water = wet->add_to_graph(graph, *targets, wet_in);
    if (!water) return std::unexpected(water.error());
    tuning.standing_water = *water;
    auto hdr = lighting->add_to_graph(graph, *targets, k_extent, light, glm::inverse(vp), sc.camera,
                                      {}, {}, false, {}, VK_NULL_HANDLE, VK_NULL_HANDLE,
                                      tuning);
    if (!hdr) return std::unexpected(hdr.error());
    return quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
}

// Pixel column whose floor point is at world x (rows: z), for a view
// `half_m` either side of the origin.
[[nodiscard]] std::uint32_t column_at(float x, float half_m = k_half_m) {
    return static_cast<std::uint32_t>((x / half_m * 0.5F + 0.5F) * static_cast<float>(k_extent.width));
}

TEST(GpuRainCover, CoveredGroundStaysDry) {
    QUAT_REQUIRE_GPU(g);
    Scene dry;
    Scene wet;
    wet.weather.wetness = 0.5F;
    wet.roof = true;
    auto a = render(*g, dry);
    ASSERT_OK(a);
    auto b = render(*g, wet);
    ASSERT_OK(b);
    // Rows inside the map (it spans +-48 m, the floor +-20 m), away from the
    // roof's edge at x = 0: covered at x = -10, open at x = +10.
    for (const std::uint32_t y : {16U, 32U, 48U}) {
        const glm::vec4 dry_cov = a->rgba16f(column_at(-10.0F), y);
        const glm::vec4 wet_cov = b->rgba16f(column_at(-10.0F), y);
        const glm::vec4 dry_open = a->rgba16f(column_at(10.0F), y);
        const glm::vec4 wet_open = b->rgba16f(column_at(10.0F), y);
        EXPECT_NEAR(wet_cov.g, dry_cov.g, 1e-3F) << "under the roof: dry";
        EXPECT_LT(wet_open.g, 0.8F * dry_open.g) << "in the open: wet and darker";
    }
}

// Zoomed in on the roof's edge (x = 0; ~6 pixels per map texel), the wet
// ground ramps to dry smoothly: no step where the filter crosses a texel.
TEST(GpuRainCover, TheCoverEdgeIsSmooth) {
    QUAT_REQUIRE_GPU(g);
    Scene dry;
    dry.view_half_m = 1.0F;
    Scene wet = dry;
    wet.weather.wetness = 0.5F;
    wet.roof = true;
    auto a = render(*g, dry);
    ASSERT_OK(a);
    auto b = render(*g, wet);
    ASSERT_OK(b);
    for (const std::uint32_t y : {16U, 40U}) {
        std::vector<float> ratio;
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            ratio.push_back(b->rgba16f(x, y).g / std::max(a->rgba16f(x, y).g, 1e-6F));
        }
        const auto [lo, hi] = std::minmax_element(ratio.begin(), ratio.end());
        const float range = *hi - *lo;
        ASSERT_GT(range, 0.1F) << "the view spans wet and dry ground";
        float jump = 0.0F;
        for (std::size_t x = 1; x < ratio.size(); ++x) jump = std::max(jump, std::abs(ratio[x] - ratio[x - 1]));
        EXPECT_LT(jump, 0.12F * range) << "largest step between neighbouring pixels, row " << y;
    }
}

// The rain-occlusion map spans +-48 m: under the roof the cover holds well
// inside it and fades out over its outer 10 %, rather than ending at a hard
// square edge that would sweep across distant ground as the camera moves.
TEST(GpuRainCover, CoverFadesOutAtTheMapEdge) {
    QUAT_REQUIRE_GPU(g);
    Scene dry;
    dry.view_half_m = 50.0F;
    Scene wet = dry;
    wet.weather.wetness = 0.5F;
    wet.roof = true;
    auto a = render(*g, dry);
    ASSERT_OK(a);
    auto b = render(*g, wet);
    ASSERT_OK(b);
    const auto wet_share = [&](float x) {
        const std::uint32_t col = column_at(x, 50.0F);
        const float d = a->rgba16f(col, 32).g;
        return 1.0F - b->rgba16f(col, 32).g / std::max(d, 1e-6F); // 0 dry .. darkening when wet
    };
    const float open_ground = wet_share(30.0F);
    ASSERT_GT(open_ground, 0.2F) << "wet ground darkens";
    EXPECT_NEAR(wet_share(-30.0F), 0.0F, 1e-3F) << "covered, well inside the map";
    EXPECT_GT(wet_share(-44.5F), 0.05F * open_ground) << "the cover is fading near the edge";
    EXPECT_LT(wet_share(-44.5F), 0.95F * open_ground);
    EXPECT_GT(wet_share(-47.8F), 0.8F * open_ground) << "almost open at the edge";
}

// Snow buries what is lower than the snowpack (R13.2): a 3 cm riser (a path
// or kerb edge facing -x) over the flat bed shows the same snow surface as
// the ground in front of it, so no bare line runs along the edge; a wall
// face 1.5 m up stays bare. The sun lights -x faces so a bare face is not
// black. Without the bed, the riser kept its material (the snowfall
// screenshot's dark line along the buried path).
TEST(GpuRainCover, SnowBuriesALowStep) {
    QUAT_REQUIRE_GPU(g);
    Scene ground;
    ground.weather.snow = 0.75F; // the snowfall scene: 0.225 m deep
    ground.sun = {-0.6F, 0.8F, 0.2F};
    Scene riser = ground;
    riser.surface_y = 0.03F;
    riser.surface_normal = {-1.0F, 0.0F, 0.0F};
    Scene bare_riser = riser;
    bare_riser.weather.snow = 0.0F;
    Scene wall = riser;
    wall.surface_y = 1.5F;
    Scene bare_wall = wall;
    bare_wall.weather.snow = 0.0F;
    auto snowy_ground = render(*g, ground);
    ASSERT_OK(snowy_ground);
    auto snowy_riser = render(*g, riser);
    ASSERT_OK(snowy_riser);
    auto bare_r = render(*g, bare_riser);
    ASSERT_OK(bare_r);
    auto snowy_wall = render(*g, wall);
    ASSERT_OK(snowy_wall);
    auto bare_w = render(*g, bare_wall);
    ASSERT_OK(bare_w);
    for (const std::uint32_t y : {16U, 32U, 48U}) {
        for (const float x : {-10.0F, 5.0F}) {
            const std::uint32_t col = column_at(x);
            const float snow_g = snowy_ground->rgba16f(col, y).g;
            ASSERT_GT(snow_g, 1.3F * bare_r->rgba16f(col, y).g) << "snow is brighter than the bare riser";
            EXPECT_NEAR(snowy_riser->rgba16f(col, y).g, snow_g, 0.05F * snow_g)
                << "the buried riser matches the snow in front of it, x " << x << " row " << y;
            const float wall_g = bare_w->rgba16f(col, y).g;
            ASSERT_GT(wall_g, 0.0F) << "the sun lights the wall face";
            EXPECT_NEAR(snowy_wall->rgba16f(col, y).g, wall_g, 0.03F * wall_g)
                << "1.5 m up, above the snowpack, the wall stays bare";
        }
    }
}

// The riser right at its edge, with the path's top in the map just behind
// it: its foot, middle and top-edge rows all match the snow in front. The
// path's top, 3 cm up, is no roof over its own riser, and the bed beside the
// riser is the ground, not the path.
TEST(GpuRainCover, SnowBuriesARiserUpToItsTopEdge) {
    QUAT_REQUIRE_GPU(g);
    Scene ground;
    ground.weather.snow = 0.75F;
    ground.sun = {-0.6F, 0.8F, 0.2F};
    ground.view_half_m = 1.0F;
    ground.step_top_y = 0.03F;
    auto snowy_ground = render(*g, ground);
    ASSERT_OK(snowy_ground);
    for (const float y : {0.001F, 0.015F, 0.029F}) {
        Scene riser = ground;
        riser.surface_y = y;
        riser.surface_normal = {-1.0F, 0.0F, 0.0F};
        Scene bare = riser;
        bare.weather.snow = 0.0F;
        auto snowy_riser = render(*g, riser);
        ASSERT_OK(snowy_riser);
        auto bare_riser = render(*g, bare);
        ASSERT_OK(bare_riser);
        for (const float x : {-0.2F, -0.05F, -0.01F}) {
            const std::uint32_t col = column_at(x, 1.0F);
            for (const std::uint32_t row : {16U, 32U, 48U}) {
                const float snow_g = snowy_ground->rgba16f(col, row).g;
                ASSERT_GT(snow_g, 1.3F * bare_riser->rgba16f(col, row).g);
                EXPECT_NEAR(snowy_riser->rgba16f(col, row).g, snow_g, 0.03F * snow_g)
                    << "riser row y " << y << " m at x " << x << " m, pixel row " << row;
            }
        }
    }
}

TEST(GpuRainCover, WithoutTheMapEverythingIsWet) {
    QUAT_REQUIRE_GPU(g);
    Scene dry;
    Scene wet;
    wet.weather.wetness = 0.5F;
    wet.roof = false;
    auto a = render(*g, dry);
    ASSERT_OK(a);
    auto b = render(*g, wet);
    ASSERT_OK(b);
    EXPECT_LT(b->rgba16f(column_at(-10.0F), 32).g, 0.8F * a->rgba16f(column_at(-10.0F), 32).g);
}

TEST(GpuRainCover, RainRingsThePuddles) {
    QUAT_REQUIRE_GPU(g);
    // Soaked ground with puddles, the camera in the sun's mirror direction:
    // still water reflects evenly; landing drops scatter the reflection.
    Scene calm;
    calm.weather.wetness = 1.0F;
    calm.camera = glm::vec3(-k_sun.x, k_sun.y, -k_sun.z) * 2000.0F;
    Scene rain = calm;
    rain.ripples = 1.0F;
    auto a = render(*g, calm);
    ASSERT_OK(a);
    auto b = render(*g, rain);
    ASSERT_OK(b);
    int changed = 0;
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            const float da = a->rgba16f(x, y).g;
            const float db = b->rgba16f(x, y).g;
            ASSERT_TRUE(std::isfinite(db));
            changed += std::abs(da - db) > 0.02F * std::max(da, 1e-3F);
        }
    }
    EXPECT_GT(changed, 40) << "puddle pixels disturbed by ripples";
}

TEST(GpuRainCover, LightningFlashLightsTheScene) {
    QUAT_REQUIRE_GPU(g);
    Scene night;
    Scene flash;
    flash.flash = 1.0F;
    flash.roof = true;
    night.roof = true;
    auto a = render(*g, night);
    ASSERT_OK(a);
    auto b = render(*g, flash);
    ASSERT_OK(b);
    const float open_gain = b->rgba16f(column_at(10.0F), 32).g - a->rgba16f(column_at(10.0F), 32).g;
    const float covered_gain =
        b->rgba16f(column_at(-10.0F), 32).g - a->rgba16f(column_at(-10.0F), 32).g;
    EXPECT_GT(open_gain, 0.2F);
    EXPECT_GT(covered_gain, 0.0F);              // the deck's light reaches under the porch...
    EXPECT_LT(covered_gain, 0.6F * open_gain);  // ...less than the open ground
}

} // namespace
