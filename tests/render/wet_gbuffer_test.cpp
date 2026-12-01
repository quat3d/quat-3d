// Wet ground in the GBuffer (R14.1, WeatherGBufferPass): the standing-water
// mask the pass writes against the CPU mirror of lib/standing_water.slang over
// several terrain tiles (attributes bound per tile, flow-only drainage, the
// fade at the tiles' reach), near the camera on a twisted tile, and under a
// normal-mapped surface; then what the lit puddle shows — the scene around it
// through the screen-space reflections, and a mirror's specular that noisy
// GTAO and grass-blade silhouettes do not punch holes in.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/standing_water.hpp"
#include "engine/renderer/weather_gbuffer_pass.hpp"
#include "render/wet_gbuffer_fixture.hpp"
#include "render/wet_ground_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

using namespace quat::test::wet; // the harness (wet_gbuffer_fixture.hpp)

namespace {

// ---------------------------------------------------------------------------
// Four 20 m tiles around the origin, each with its own attributes, bound in
// an order unlike their layout: a tile bound to the wrong slot, or a flow
// channel the GPU drops, changes the mask.

constexpr float k_tile_m = 20.0F;

struct FourTiles {
    std::vector<WaterTile> tiles; // binding order
};

std::expected<FourTiles, Error> four_tiles(quat::test::GpuContext& g) {
    FourTiles out;
    struct Spec {
        glm::vec2 origin;
        std::function<glm::vec2(glm::vec2)> attributes;
    };
    const std::array<Spec, 4> specs{{
        // +x +z: a crest, never floods.
        {{0.0F, 0.0F}, [](glm::vec2) { return glm::vec2(-1.0F, 0.0F); }},
        // -x -z: a hollow deepening toward -z.
        {{-k_tile_m, -k_tile_m}, [](glm::vec2 xz) { return glm::vec2(-xz.y / 25.0F, 0.0F); }},
        // +x -z: flat (concavity 0) with a drainage line whose catchment
        // grows toward +x: only the flow term floods it.
        {{0.0F, -k_tile_m}, [](glm::vec2 xz) { return glm::vec2(0.0F, xz.x / k_tile_m); }},
        // -x +z: a hollow deepening toward -x.
        {{-k_tile_m, 0.0F}, [](glm::vec2 xz) { return glm::vec2(-xz.x / 25.0F, 0.0F); }},
    }};
    for (const Spec& s : specs) {
        auto t = quat::test::make_water_tile(g, s.origin, k_tile_m, 21, s.attributes);
        if (!t) return std::unexpected(t.error());
        out.tiles.push_back(std::move(*t));
    }
    return out;
}

} // namespace

TEST(GpuWetGBuffer, DryWeatherDeclaresNothing) {
    QUAT_REQUIRE_GPU(g);
    auto mesh_pass = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer, g->shader_dir);
    ASSERT_OK(mesh_pass);
    auto wet = r::WeatherGBufferPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(wet);
    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    auto gbuffer = mesh_pass->add_to_graph(graph, k_extent, top_down(20.0F).view_proj,
                                          std::span<const r::DrawItem>{});
    ASSERT_OK(gbuffer);
    r::WeatherGBufferInputs in{.weather = r::WeatherSurfaces{}, .extent = k_extent};
    auto water = wet->add_to_graph(graph, *gbuffer, in);
    ASSERT_OK(water);
    EXPECT_FALSE(water->valid()) << "dry weather leaves the GBuffer as drawn";
}

TEST(GpuWetGBuffer, MaskFollowsEachBoundTileAndItsDrainage) {
    QUAT_REQUIRE_GPU(g);
    auto four = four_tiles(*g);
    ASSERT_OK(four);
    const Mesh floor = flat_floor(k_tile_m);
    Scene s;
    s.view = top_down(k_tile_m);
    s.objects = {{&floor}};
    for (const WaterTile& t : four->tiles) s.tiles.push_back(&t);
    auto mask = render_mask(*g, s);
    ASSERT_OK(mask);
    const float level = s.weather.puddle_level();
    const auto want = [&](std::uint32_t x, std::uint32_t y) -> std::optional<float> {
        const glm::vec2 xz = floor_xz(x, y, k_tile_m);
        return sw::cover(level, 1.0F, xz, quat::test::ground_over(s.tiles, xz));
    };
    const MaskCheck all = compare_mask(*mask, want);
    EXPECT_GT(all.water, k_extent.width * k_extent.height / 8) << "the hollows and the channel flood";
    EXPECT_GT(all.dry, k_extent.width * k_extent.height / 8) << "the crest stays dry";
    EXPECT_LE(all.mismatches, all.compared / 100) << "the GPU mask differs from the CPU mirror";
    EXPECT_LT(all.mean_error(), 0.02);

    // The drainage tile (+x, -z) floods by its flow alone: its wet end has
    // water, its dry end none.
    const MaskCheck channel = compare_mask(*mask, [&](std::uint32_t x, std::uint32_t y) {
        const glm::vec2 xz = floor_xz(x, y, k_tile_m);
        return xz.x > 0.5F && xz.y < -0.5F ? want(x, y) : std::nullopt;
    });
    EXPECT_GT(channel.water, 50U) << "the drainage line holds water";
    EXPECT_GT(channel.dry, 50U) << "its upper reach stays dry";
    EXPECT_LE(channel.mismatches, channel.compared / 100);
    EXPECT_LT(channel.mean_error(), 0.02);
}

// Past the bound tiles' reach the terrain's shape fades into the noise field
// over the last tenth of it (review N2): a soft circle, not a tile edge.
TEST(GpuWetGBuffer, TheTerrainShapeFadesOutAtTheTilesReach) {
    QUAT_REQUIRE_GPU(g);
    auto four = four_tiles(*g);
    ASSERT_OK(four);
    const Mesh floor = flat_floor(k_tile_m);
    Scene s;
    s.view = top_down(k_tile_m);
    s.objects = {{&floor}};
    for (const WaterTile& t : four->tiles) s.tiles.push_back(&t);
    s.reach_m = 12.0F;
    auto mask = render_mask(*g, s);
    ASSERT_OK(mask);
    const float level = s.weather.puddle_level();
    const auto at = [&](std::uint32_t x, std::uint32_t y, float lo, float hi,
                        bool terrain) -> std::optional<float> {
        const glm::vec2 xz = floor_xz(x, y, k_tile_m);
        const float d = glm::length(xz);
        if (d < lo || d > hi) return std::nullopt;
        return sw::cover(level, 1.0F, xz,
                         terrain ? quat::test::ground_over(s.tiles, xz) : sw::GroundWater{});
    };
    const MaskCheck inside =
        compare_mask(*mask, [&](std::uint32_t x, std::uint32_t y) { return at(x, y, 0.0F, 10.5F, true); });
    const MaskCheck outside =
        compare_mask(*mask, [&](std::uint32_t x, std::uint32_t y) { return at(x, y, 12.5F, 1e9F, false); });
    EXPECT_GT(inside.compared, 500U);
    EXPECT_GT(outside.compared, 1000U);
    EXPECT_LE(inside.mismatches, inside.compared / 100) << "within the reach: the terrain's shape";
    EXPECT_LE(outside.mismatches, outside.compared / 100) << "beyond it: the noise field";
    EXPECT_LT(inside.mean_error(), 0.02);
    EXPECT_LT(outside.mean_error(), 0.02);
}

// Near the camera the rendered triangles and the bilinear height disagree by
// up to a quarter of a texel quad's twist (20 cm here, 4 m texels): the
// "on the terrain" tolerance must allow for it (review N1), or the field
// falls back to the noise puddles in triangular patches. The tile is a crest
// (never floods), so any water in view is the noise field showing through.
TEST(GpuWetGBuffer, NearTheCameraATwistedTileKeepsItsShape) {
    QUAT_REQUIRE_GPU(g);
    auto tile = quat::test::make_water_tile(
        *g, glm::vec2(-8.0F), 16.0F, 5, [](glm::vec2) { return glm::vec2(-0.6F, 0.0F); },
        [](glm::vec2 xz) { return 0.05F * xz.x * xz.y; });
    ASSERT_OK(tile);
    const Mesh ground = tile_mesh(*tile);
    Scene s;
    s.view = perspective({0.0F, 1.6F, 7.0F}, {0.0F, 0.0F, 0.0F}, 70.0F);
    s.objects = {{&ground}};
    s.tiles = {&*tile};
    auto mask = render_mask(*g, s);
    ASSERT_OK(mask);
    const float level = s.weather.puddle_level();
    std::uint32_t off_bilinear = 0; // pixels where the mesh is > 12 cm off the bilinear height
    const MaskCheck c = compare_mask(*mask, [&](std::uint32_t x, std::uint32_t y) -> std::optional<float> {
        const std::optional<glm::vec3> p = trace(ground, pixel_ray(s.view, x, y));
        if (!p) return std::nullopt;
        const glm::vec2 xz(p->x, p->z);
        if (std::abs(xz.x) > 7.5F || std::abs(xz.y) > 7.5F) return std::nullopt; // stay off the edge
        off_bilinear += std::abs(p->y - tile->height(xz)) > 0.12F ? 1U : 0U;
        return sw::cover(level, tile->normal(xz).y, xz, tile->ground(xz));
    });
    EXPECT_GT(c.compared, 1500U);
    EXPECT_GT(off_bilinear, 100U) << "the view sees the triangles depart from the bilinear height";
    EXPECT_GT(c.dry, c.compared * 9 / 10) << "the crest holds no water";
    EXPECT_LE(c.mismatches, c.compared / 100) << "the field switched to the noise puddles";
    EXPECT_LT(c.mean_error(), 0.02);
}

// Flatness is the geometric surface's (review B3): a normal-mapped floor
// (here: shading normals tilted 25 degrees over flat geometry) holds the same
// puddles as a plain one — on terrain by the tile's normal, off it by the
// depth buffer's — so the grass and the GBuffer agree.
TEST(GpuWetGBuffer, FlatnessIgnoresTheShadingNormal) {
    QUAT_REQUIRE_GPU(g);
    auto tile = quat::test::make_water_tile(*g, glm::vec2(-k_tile_m), 2.0F * k_tile_m, 41,
                                            [](glm::vec2 xz) { return glm::vec2(xz.x / 25.0F, 0.0F); });
    ASSERT_OK(tile);
    const Mesh tilted = flat_floor(k_tile_m, {0.47F, 1.0F, 0.0F}); // n.y = 0.905: "too steep"
    const float level = r::WeatherSurfaces{.wetness = k_soaked}.puddle_level();
    for (const bool on_terrain : {true, false}) {
        Scene s;
        s.view = top_down(k_tile_m);
        s.objects = {{&tilted}};
        if (on_terrain) s.tiles = {&*tile};
        auto mask = render_mask(*g, s);
        ASSERT_OK(mask);
        const MaskCheck c = compare_mask(*mask, [&](std::uint32_t x, std::uint32_t y) {
            const glm::vec2 xz = floor_xz(x, y, k_tile_m);
            return std::optional<float>(
                sw::cover(level, 1.0F, xz, on_terrain ? tile->ground(xz) : sw::GroundWater{}));
        });
        EXPECT_GT(c.water, 300U) << (on_terrain ? "terrain" : "noise field");
        EXPECT_LE(c.mismatches, c.compared / 100) << (on_terrain ? "terrain" : "noise field");
        EXPECT_LT(c.mean_error(), 0.02) << (on_terrain ? "terrain" : "noise field");
    }
}

// ---------------------------------------------------------------------------
// The lit puddle.

namespace {

// A floor over a flooded tile (every flat pixel open water), seen from 1.5 m
// up, and a sunlit red panel standing on it 5 m ahead.
struct PuddleScene {
    Mesh floor = flat_floor(6.0F);
    Mesh panel;
    std::optional<WaterTile> tile;
};

std::expected<PuddleScene, Error> puddle_scene(quat::test::GpuContext& g) {
    PuddleScene p;
    add_quad(p.panel, {{{-1.0F, 0.0F, -1.0F}, {1.0F, 0.0F, -1.0F}, {1.0F, 1.5F, -1.0F}, {-1.0F, 1.5F, -1.0F}}},
             {0.0F, 0.0F, 1.0F});
    auto tile = quat::test::make_water_tile(g, glm::vec2(-6.0F), 12.0F, 25,
                                            [](glm::vec2) { return glm::vec2(1.0F, 0.0F); });
    if (!tile) return std::unexpected(tile.error());
    p.tile.emplace(std::move(*tile));
    return p;
}

const View k_puddle_view = perspective({0.0F, 1.5F, 4.0F}, {0.0F, 0.3F, 0.0F});

} // namespace

// The puddle mirrors what stands beside it (review B2): with the wet surface
// in the GBuffer, SSR traces the water's mirror lobe and finds the red panel,
// where a rough dry GBuffer left SSR nothing to trace and the puddle showed
// only the sky.
TEST(GpuWetGBuffer, PuddleReflectsANearbyOccluderNotTheSky) {
    QUAT_REQUIRE_GPU(g);
    auto p = puddle_scene(*g);
    ASSERT_OK(p);
    Scene s;
    s.view = k_puddle_view;
    s.objects = {{&p->floor}, {&p->panel, {1.0F, 0.05F, 0.05F}, 0.8F}};
    s.tiles = {&*p->tile};
    s.sky = true;
    // The panel's mid-height point mirrored below the floor crosses it at
    // z = 4 - 5 * (1.5 / 2.25).
    const glm::uvec2 reflection = pixel_of(s.view, {0.0F, 0.0F, 4.0F - 5.0F * (1.5F / 2.25F)});
    s.ssr = true;
    auto with = render_hdr(*g, s, 4);
    ASSERT_OK(with);
    s.ssr = false;
    auto without = render_hdr(*g, s, 1);
    ASSERT_OK(without);
    const glm::vec4 mirrored = with->rgba16f(reflection.x, reflection.y);
    const glm::vec4 sky_only = without->rgba16f(reflection.x, reflection.y);
    EXPECT_GT(sky_only.b, sky_only.r) << "without SSR the water shows the pale blue sky";
    EXPECT_GT(mirrored.r, mirrored.b) << "the puddle shows the red panel, not the sky";
    EXPECT_LT(mirrored.b, 0.5F * sky_only.b) << "the panel hides the sky in the reflection";
}

// A mirror's specular is not punched out by noisy GTAO (review B1): with
// visibility jittering 0.80 / 0.95 from pixel to pixel (ordinary GTAO noise
// on ground under grass), and grass-blade stand-ins (thin upright cards)
// standing in the water, every open-water pixel keeps its reflection. The
// cone test at roughness 0.03 used to step to 0 at grazing angles (black
// speckles); the blades' silhouettes turned the depth normal toward the
// camera and the horizon test to 0.
TEST(GpuWetGBuffer, WaterSpecularIsNotSpeckledUnderNoisyGtao) {
    QUAT_REQUIRE_GPU(g);
    auto p = puddle_scene(*g);
    ASSERT_OK(p);
    Mesh blades;
    for (int i = 0; i < 12; ++i) {
        const float x = -2.5F + 0.45F * static_cast<float>(i);
        const float z = -3.0F + 0.37F * static_cast<float>(i % 5);
        add_quad(blades, {{{x, 0.0F, z}, {x + 0.04F, 0.0F, z}, {x + 0.04F, 0.3F, z}, {x, 0.3F, z}}},
                 {0.0F, 0.0F, 1.0F});
    }
    Scene s;
    s.view = k_puddle_view;
    s.objects = {{&p->floor}, {&blades, {0.1F, 0.4F, 0.05F}, 0.6F}};
    s.tiles = {&*p->tile};
    s.sky = true;
    auto mask = render_mask(*g, s);
    ASSERT_OK(mask);
    auto open = render_hdr(*g, s);
    ASSERT_OK(open);
    s.ao = [](std::uint32_t x, std::uint32_t y) { return (x + y) % 2 == 0 ? 0.80F : 0.95F; };
    auto noisy = render_hdr(*g, s);
    ASSERT_OK(noisy);
    Scene dry = s;
    dry.weather = r::WeatherSurfaces{};
    auto dry_img = render_hdr(*g, dry);
    ASSERT_OK(dry_img);

    std::uint32_t water = 0;
    std::uint32_t grazing = 0;
    float worst = std::numeric_limits<float>::max();
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            if ((*mask)[static_cast<std::size_t>(y) * k_extent.width + x] < 0.95F) continue;
            ++water;
            const float lit = luminance(noisy->rgba16f(x, y));
            const float unoccluded = luminance(open->rgba16f(x, y));
            const float dry_ground = luminance(dry_img->rgba16f(x, y));
            grazing += y < k_extent.height / 2 ? 1U : 0U;
            ASSERT_GT(unoccluded, 0.0F);
            // Looking down, soaked ground is darker than dry (albedo x 0.2
            // under a 2 % reflection: about 0.3 of it); never near-black.
            EXPECT_GT(lit, 0.2F * dry_ground) << "a dark speckle in the water at " << x << ", " << y;
            worst = std::min(worst, lit / unoccluded);
        }
    }
    EXPECT_GT(water, 1000U);
    EXPECT_GT(grazing, 300U) << "the view reaches grazing reflections";
    EXPECT_GT(worst, 0.6F) << "GTAO noise steps the water's reflection";
    if (std::getenv("WET_DEBUG") != nullptr) std::printf("worst ratio %.3f\n", worst);
}
