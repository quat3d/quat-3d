// R15.1: the tier-0 radiance cache end to end — the GBuffer, the voxel
// scene, the probe rays, relocation, the atlas blends and the lighting
// pass's indirect diffuse term. Assertions are ratios to in-test references
// (the same frame with GI off, or another point of the same scene), never
// absolute luminance.
//
//   * Furnace: a floor under a uniform sky of radiance L sees only sky above
//     it, so its irradiance is E / pi = L: GI on matches the flat ambient.
//   * Colour bleeding: in an open-topped room with a red and a green wall,
//     the floor's indirect light is red beside the red wall and green beside
//     the green one.
//   * No leaks: inside a closed box lit from outside, the indirect light is
//     a small fraction of the indirect light on the ground outside.
//   * The voxel scene is built once for a static scene, again when a draw
//     moves; the cache converges under its hysteresis.

#include <algorithm>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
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

constexpr VkExtent2D k_extent{128, 128};

struct Box {
    glm::vec3 lo;
    glm::vec3 hi;
    int       material = 0;
};

struct Scene {
    std::vector<asset::MeshAsset>     meshes;
    std::vector<asset::MaterialAsset> materials;
    std::vector<glm::mat4>            models;
    std::vector<int>                  material_of;
    occ::Camera                       cam;

    [[nodiscard]] std::vector<r::DrawItem> draws() const {
        std::vector<r::DrawItem> out;
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            out.push_back({&meshes[i], &materials[static_cast<std::size_t>(material_of[i])],
                           models[i]});
        }
        return out;
    }
};

std::expected<asset::MaterialAsset, Error> upload_color(quat::test::GpuContext& g,
                                                        const glm::vec3& albedo) {
    asset::PbrMaterialParams params;
    params.base_color_factor = {albedo, 1.0F};
    params.metallic_factor = 0.0F;
    params.roughness_factor = 1.0F;
    return asset::upload_material(params, asset::MaterialTextures{}, g.allocator, g.transfer);
}

std::expected<Scene, Error> make_scene(quat::test::GpuContext& g, const std::vector<Box>& boxes,
                                       const std::vector<glm::vec3>& colors,
                                       const occ::Camera& cam) {
    Scene s;
    for (const glm::vec3& c : colors) {
        auto m = upload_color(g, c);
        if (!m) return std::unexpected(m.error());
        s.materials.push_back(std::move(*m));
    }
    for (const Box& b : boxes) {
        auto mesh = occ::upload_box(g, b.lo, b.hi);
        if (!mesh) return std::unexpected(mesh.error());
        s.meshes.push_back(std::move(*mesh));
        s.models.emplace_back(1.0F);
        s.material_of.push_back(b.material);
    }
    s.cam = cam;
    return s;
}

r::GiSettings test_gi() {
    r::GiSettings s;
    s.enabled = true;
    // 16.5 x 7.5 m around the camera: the tests place their cameras so the
    // floor points they read lie inside it, away from its fade band.
    s.probes_xz = 12;
    s.probes_y = 6;
    s.probe_spacing_m = 1.5F;
    s.rays_per_probe = 64;
    s.hysteresis = 0.5F; // converges in a few frames
    return s;
}

struct Passes {
    r::MeshPass                      mesh;
    r::LightingPass                  lighting;
    r::ProbeVolume                   probes;
    std::unique_ptr<r::VoxelTracer>  tracer;
};

std::expected<Passes, Error> make_passes(quat::test::GpuContext& g) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());
    auto probes = r::ProbeVolume::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!probes) return std::unexpected(probes.error());
    auto tracer = r::VoxelTracer::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!tracer) return std::unexpected(tracer.error());
    return Passes{std::move(*mesh), std::move(*lighting), std::move(*probes), std::move(*tracer)};
}

// The lit HDR of the last of `frames` frames (and of the one before it), GI
// on with `gi`, or one frame with GI off.
struct Frames {
    quat::test::HostImage last;
    quat::test::HostImage previous;
};

std::expected<Frames, Error> render(quat::test::GpuContext& g, Passes& p, const Scene& scene,
                                    const r::DirectionalLightParams& light,
                                    const r::GiSettings& gi, int frames,
                                    std::span<const r::TerrainHeightTile> terrain = {}) {
    const std::vector<r::DrawItem> items = scene.draws();
    const r::InstancedDrawList batched = r::batch_draws(items);
    r::GiLighting gl;
    gl.sun_to = glm::normalize(glm::vec3(light.direction));
    gl.sun_radiance = glm::vec3(light.color) * light.color.w;
    gl.ambient = glm::vec3(light.ambient);
    gl.sky_mode = 0;
    Frames out;
    const int count = gi.enabled ? frames : 1;
    for (int f = 0; f < count; ++f) {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = p.mesh.add_to_graph(graph, k_extent, scene.cam.view_proj, items);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        r::LightingTuning tuning;
        if (gi.enabled) {
            const r::ProbeCascade& grid = p.probes.place(gi, scene.cam.position);
            r::VoxelSceneInputs in;
            in.draws = &batched;
            in.terrain = terrain;
            if (auto v = p.tracer->prepare(graph, 0, grid, in); !v) {
                return std::unexpected(v.error());
            }
            auto view = p.probes.update(graph, 0, gi, *p.tracer, gl, static_cast<std::uint32_t>(f));
            if (!view) return std::unexpected(view.error());
            tuning.gi = *view;
        }
        auto hdr = p.lighting.add_to_graph(graph, *gbuffer, k_extent, light,
                                           glm::inverse(scene.cam.view_proj), scene.cam.position,
                                           {}, {}, false, {}, VK_NULL_HANDLE, VK_NULL_HANDLE,
                                           tuning);
        if (!hdr) return std::unexpected(hdr.error());
        if (f + 2 >= count) {
            auto img = quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
            if (!img) return std::unexpected(img.error());
            (f + 1 == count ? out.last : out.previous) = std::move(*img);
            continue;
        }
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g.device,
                                                [&](VkCommandBuffer cmd) { graph.execute(cmd); });
        if (!done) return std::unexpected(done.error());
    }
    return out;
}

glm::vec3 at(const quat::test::HostImage& img, const occ::Camera& cam, const glm::vec3& p) {
    const glm::uvec2 px = occ::project(cam.view_proj, p, k_extent);
    return glm::vec3(img.rgba16f(px.x, px.y));
}

float luminance(const glm::vec3& c) { return glm::dot(c, glm::vec3(0.2126F, 0.7152F, 0.0722F)); }

TEST(GpuGiProbeVolume, FloorUnderAUniformSkyMatchesTheFlatAmbient) {
    QUAT_REQUIRE_GPU(g);
    // A floor much wider than the voxel volume (rays below the horizon hit
    // it), nothing above it; no sun, sky radiance 1 (the flat ambient).
    const occ::Camera cam = occ::look_at({0.0F, 3.0F, 6.0F}, {0.0F, 0.0F, 0.0F});
    auto scene = make_scene(*g, {{{-60.0F, -1.0F, -60.0F}, {60.0F, 0.0F, 60.0F}, 0}},
                            {glm::vec3(0.5F)}, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    auto on = render(*g, *passes, *scene, light, test_gi(), 12);
    ASSERT_OK(on);
    r::GiSettings off = test_gi();
    off.enabled = false;
    auto flat = render(*g, *passes, *scene, light, off, 1);
    ASSERT_OK(flat);
    for (const glm::vec3 p : {glm::vec3(0.0F, 0.0F, 0.0F), glm::vec3(-1.5F, 0.0F, 1.0F),
                              glm::vec3(1.2F, 0.0F, -1.0F)}) {
        const float ratio = luminance(at(on->last, cam, p)) / luminance(at(flat->last, cam, p));
        EXPECT_NEAR(ratio, 1.0F, 0.12F) << "at " << p.x << "," << p.z;
    }
    // The cache, not the fallback, lights the floor: half its intensity
    // halves the light.
    r::GiSettings half = test_gi();
    half.intensity = 0.5F;
    auto dim = render(*g, *passes, *scene, light, half, 12);
    ASSERT_OK(dim);
    const glm::vec3 centre(0.0F, 0.0F, 0.0F);
    EXPECT_NEAR(luminance(at(dim->last, cam, centre)) / luminance(at(on->last, cam, centre)), 0.5F,
                0.03F);
}

// The fade band: over the volume's outermost spacing the cache's light
// blends into the fallback by its coverage a, once. Under a uniform sky the
// cache's light equals the flat ambient, so GI on matches GI off across the
// band (coverage applied twice read 1 - a + a^2: 0.75 at a = 0.5), and half
// the cache's intensity gives 1 - a / 2, a change only the cache causes.
TEST(GpuGiProbeVolume, FadeBandBlendsTheCacheIntoTheFallbackOnce) {
    QUAT_REQUIRE_GPU(g);
    r::GiSettings gi = test_gi();
    gi.cascades = 1;
    const glm::vec3 eye(0.0F, 3.0F, 0.0F);
    // The lattice's +x edge and the fade band's width (one spacing).
    const r::ProbeGrid grid = r::probe_grid_around(gi, eye);
    const float edge = grid.min_corner().x + grid.extent().x;
    const occ::Camera cam = occ::look_at(eye, {edge - 0.75F, 0.0F, 0.0F});
    auto scene = make_scene(*g, {{{-60.0F, -1.0F, -60.0F}, {60.0F, 0.0F, 60.0F}, 0}},
                            {glm::vec3(0.5F)}, cam);
    ASSERT_OK(scene);
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    r::GiSettings half = gi;
    half.intensity = 0.5F;
    r::GiSettings off = gi;
    off.enabled = false;
    auto p1 = make_passes(*g);
    ASSERT_OK(p1);
    auto on = render(*g, *p1, *scene, light, gi, 12);
    ASSERT_OK(on);
    auto p2 = make_passes(*g);
    ASSERT_OK(p2);
    auto dim = render(*g, *p2, *scene, light, half, 12);
    ASSERT_OK(dim);
    auto flat = render(*g, *p1, *scene, light, off, 1);
    ASSERT_OK(flat);
    // A point well inside calibrates the cache's own error (its light over
    // the flat ambient's there).
    const glm::vec3 inside(edge - 3.0F * grid.spacing, 0.0F, 0.0F);
    const float calib = luminance(at(on->last, cam, inside)) / luminance(at(flat->last, cam, inside));
    for (const float a : {0.25F, 0.5F, 0.75F}) {
        const glm::vec3 p(edge - a * grid.spacing, 0.0F, 0.0F);
        const float lit_on = luminance(at(on->last, cam, p));
        const float ratio = lit_on / luminance(at(flat->last, cam, p)) / calib;
        EXPECT_NEAR(ratio, 1.0F, 0.05F) << "coverage " << a;
        EXPECT_NEAR(luminance(at(dim->last, cam, p)) / lit_on, 1.0F - 0.5F * a, 0.04F)
            << "coverage " << a;
    }
}

// Cascades: a floor point beyond the finest level's volume (12 probes x
// 1.5 m around the camera: +-8.25 m) but inside the next one (+-16.5 m) is
// lit by the cache — halving its intensity halves the light — while with a
// single level it falls back to the flat ambient.
TEST(GpuGiProbeVolume, CoarseCascadesLightBeyondTheFinestVolume) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = occ::look_at({0.0F, 3.0F, 0.0F}, {12.0F, 0.0F, 0.0F});
    auto scene = make_scene(*g, {{{-60.0F, -1.0F, -60.0F}, {60.0F, 0.0F, 60.0F}, 0}},
                            {glm::vec3(0.5F)}, cam);
    ASSERT_OK(scene);
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    const glm::vec3 far_point(12.0F, 0.0F, 0.0F);
    const auto ratio = [&](int cascades) -> float {
        r::GiSettings full = test_gi();
        full.cascades = cascades;
        r::GiSettings half = full;
        half.intensity = 0.5F;
        auto p1 = make_passes(*g);
        auto p2 = make_passes(*g);
        if (!p1 || !p2) return -1.0F;
        auto on = render(*g, *p1, *scene, light, full, 12);
        auto dim = render(*g, *p2, *scene, light, half, 12);
        if (!on || !dim) return -1.0F;
        return luminance(at(dim->last, cam, far_point)) / luminance(at(on->last, cam, far_point));
    };
    EXPECT_NEAR(ratio(1), 1.0F, 0.02F); // outside the only level: the fallback
    EXPECT_NEAR(ratio(2), 0.5F, 0.03F); // the second level covers it
}

// An open-topped room: white floor and back wall, red wall at -x, green
// wall at +x; the sun from high above (tilted along z, so it lights neither
// side wall). With no sky light, all indirect light on the floor comes off
// the walls.
std::expected<Scene, Error> make_room(quat::test::GpuContext& g, const occ::Camera& cam) {
    return make_scene(g,
                      {{{-6.0F, -0.5F, -6.0F}, {6.0F, 0.0F, 6.0F}, 0},
                       {{-6.0F, 0.0F, -6.0F}, {-5.6F, 4.0F, 6.0F}, 1},
                       {{5.6F, 0.0F, -6.0F}, {6.0F, 4.0F, 6.0F}, 2},
                       {{-6.0F, 0.0F, -6.0F}, {6.0F, 4.0F, -5.6F}, 0}},
                      {glm::vec3(0.8F), glm::vec3(0.8F, 0.1F, 0.1F), glm::vec3(0.1F, 0.8F, 0.1F)},
                      cam);
}

r::DirectionalLightParams room_sun() {
    r::DirectionalLightParams light;
    light.direction = {0.0F, 1.0F, 0.45F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F};
    return light;
}

occ::Camera room_camera() {
    return occ::look_at({0.0F, 3.0F, 6.5F}, {0.0F, 0.5F, 0.0F}, 90.0F);
}

TEST(GpuGiProbeVolume, WallsBleedTheirColourOntoTheFloor) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = room_camera();
    auto scene = make_room(*g, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    const r::DirectionalLightParams light = room_sun();
    auto on = render(*g, *passes, *scene, light, test_gi(), 16);
    ASSERT_OK(on);
    r::GiSettings off_settings = test_gi();
    off_settings.enabled = false;
    auto off = render(*g, *passes, *scene, light, off_settings, 1);
    ASSERT_OK(off);
    const glm::vec3 near_red(-4.9F, 0.0F, 0.0F);
    const glm::vec3 near_green(4.9F, 0.0F, 0.0F);
    const glm::vec3 red = at(on->last, cam, near_red) - at(off->last, cam, near_red);
    const glm::vec3 green = at(on->last, cam, near_green) - at(off->last, cam, near_green);
    // There is indirect light, tinted by the nearest wall.
    ASSERT_GT(luminance(red), 0.0F);
    ASSERT_GT(luminance(green), 0.0F);
    EXPECT_GT(red.r, 1.3F * red.g);
    EXPECT_GT(green.g, 1.3F * green.r);
    // The room is symmetric: each wall's own channel comes back about as
    // strongly on its side.
    EXPECT_NEAR(red.r / green.g, 1.0F, 0.25F);
    // The cache has converged: the last two frames agree.
    const glm::vec3 prev = at(on->previous, cam, near_red);
    const glm::vec3 last = at(on->last, cam, near_red);
    EXPECT_LT(glm::length(last - prev), 0.05F * glm::length(last));
}

// The light along the base of a wall is continuous. The biased lookup
// point there sits centimetres above the floor, as far from the probes as
// their voxel-quantised floor hits; without the tracer's hit-distance error
// in the visibility test every near probe failed it and far probes' colours
// showed in voxel-sized blocks (gi-room, PR #285).
TEST(GpuGiProbeVolume, WallBaseLightIsContinuous) {
    QUAT_REQUIRE_GPU(g);
    // gi-room (assets/scenes/gi_room.json): a 10 x 4 x 8 m room on a 0.1 m
    // floor slab, a pillar, a 3 x 2.4 m skylight, a low sun on the -x wall.
    const auto box = [](glm::vec3 c, glm::vec3 size, int m) {
        return Box{c - size * 0.5F, c + size * 0.5F, m};
    };
    const std::vector<Box> boxes{
        box({0, -0.5F, 0}, {60, 1, 60}, 0),          box({0, 0.05F, 0}, {10.6F, 0.1F, 8.6F}, 0),
        box({-5.15F, 2, 0}, {0.3F, 4, 8.6F}, 1),     box({5.15F, 2, 0}, {0.3F, 4, 8.6F}, 2),
        box({0, 2, -4.15F}, {10.6F, 4, 0.3F}, 0),    box({0, 2, 4.15F}, {10.6F, 4, 0.3F}, 0),
        box({-3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 0), box({3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 0),
        box({0, 4.15F, 2.15F}, {3.0F, 0.3F, 4.3F}, 0), box({0, 4.15F, -3.35F}, {3.0F, 0.3F, 1.9F}, 0),
        box({-2.2F, 1.1F, -1.8F}, {1, 2.2F, 1}, 0),
    };
    const occ::Camera cam = occ::look_at({0.0F, 1.7F, 3.2F}, {0.0F, 1.3F, -4.0F}, 78.0F);
    auto scene = make_scene(*g, boxes,
                            {glm::vec3(0.69F, 0.66F, 0.6F), glm::vec3(0.45F, 0.03F, 0.02F),
                             glm::vec3(0.05F, 0.25F, 0.05F)},
                            cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    r::DirectionalLightParams sun;
    sun.direction = {0.92F, 0.37F, 0.11F, 0.0F};
    sun.color = {1.0F, 0.96F, 0.9F, 3.0F};
    sun.ambient = {0.3F, 0.4F, 0.6F, 0.0F};
    r::GiSettings gi; // the defaults gi-room runs with
    gi.enabled = true;
    gi.hysteresis = 0.5F;
    auto on = render(*g, *passes, *scene, sun, gi, 16);
    ASSERT_OK(on);
    EXPECT_NEAR(passes->tracer->hit_distance_error(),
                0.5F * passes->tracer->volume(0).voxel_size / gi.probe_spacing_m, 1e-6F);
    // Pixels along the back wall's base, 3 cm above the floor, between the
    // pillar and the right wall.
    std::vector<float> lum;
    const glm::uvec2 a = occ::project(cam.view_proj, {-1.4F, 0.13F, -3.99F}, k_extent);
    const glm::uvec2 b = occ::project(cam.view_proj, {4.8F, 0.13F, -3.99F}, k_extent);
    for (std::uint32_t x = a.x; x <= b.x; ++x) {
        const float t = static_cast<float>(x - a.x) / static_cast<float>(std::max(b.x - a.x, 1U));
        const auto y = static_cast<std::uint32_t>(
            glm::mix(static_cast<float>(a.y), static_cast<float>(b.y), t) + 0.5F);
        lum.push_back(luminance(glm::vec3(on->last.rgba16f(x, y))));
    }
    ASSERT_GT(lum.size(), 32U);
    float worst = 1.0F;
    for (std::size_t i = 1; i < lum.size(); ++i) {
        const float lo = std::min(lum[i - 1], lum[i]);
        const float hi = std::max(lum[i - 1], lum[i]);
        ASSERT_GT(hi, 0.0F);
        worst = std::max(worst, hi / std::max(lo, 1e-6F));
    }
    RecordProperty("worst_step", std::to_string(worst));
    // 1.13 before the fix, 1.03 after (lavapipe).
    EXPECT_LT(worst, 1.08F); // no block edges from one pixel to the next
}

// Amortised updates (GiSettings::update_period): a quarter of the probes
// per frame converges to the light of every probe updating every frame.
TEST(GpuGiProbeVolume, AmortisedUpdatesConvergeToTheFullUpdate) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = room_camera();
    auto scene = make_room(*g, cam);
    ASSERT_OK(scene);
    const r::DirectionalLightParams light = room_sun();
    r::GiSettings full = test_gi();
    full.update_period = 1;
    r::GiSettings quarter = test_gi();
    quarter.update_period = 4;
    auto full_passes = make_passes(*g);
    ASSERT_OK(full_passes);
    auto a = render(*g, *full_passes, *scene, light, full, 24);
    ASSERT_OK(a);
    auto quarter_passes = make_passes(*g);
    ASSERT_OK(quarter_passes);
    auto b = render(*g, *quarter_passes, *scene, light, quarter, 24);
    ASSERT_OK(b);
    for (const glm::vec3& p : {glm::vec3(-4.9F, 0.0F, 0.0F), glm::vec3(0.0F, 0.0F, -2.0F),
                               glm::vec3(4.9F, 0.0F, 0.0F)}) {
        const glm::vec3 lit_full = at(a->last, cam, p);
        const glm::vec3 lit_quarter = at(b->last, cam, p);
        ASSERT_GT(luminance(lit_full), 0.0F);
        EXPECT_NEAR(luminance(lit_quarter) / luminance(lit_full), 1.0F, 0.1F)
            << p.x << " " << p.z;
    }
}

// A closed 8 x 3 x 8 m box (0.4 m walls) on a wide sunlit floor, or the
// same box with a 2 x 1.6 m window in its -x wall (facing away from the
// sun: the sky shines in, the sun does not).
std::vector<Box> box_room(bool window) {
    std::vector<Box> boxes{
        {{-40.0F, -0.5F, -40.0F}, {40.0F, 0.0F, 40.0F}, 0},
        {{3.6F, 0.0F, -4.0F}, {4.0F, 3.0F, 4.0F}, 0},
        {{-4.0F, 0.0F, -4.0F}, {4.0F, 3.0F, -3.6F}, 0},
        {{-4.0F, 0.0F, 3.6F}, {4.0F, 3.0F, 4.0F}, 0},
        {{-4.0F, 3.0F, -4.0F}, {4.0F, 3.4F, 4.0F}, 0},
    };
    if (!window) {
        boxes.push_back({{-4.0F, 0.0F, -4.0F}, {-3.6F, 3.0F, 4.0F}, 0});
        return boxes;
    }
    boxes.push_back({{-4.0F, 0.0F, -4.0F}, {-3.6F, 3.0F, -1.0F}, 0});
    boxes.push_back({{-4.0F, 0.0F, 1.0F}, {-3.6F, 3.0F, 4.0F}, 0});
    boxes.push_back({{-4.0F, 0.0F, -1.0F}, {-3.6F, 0.8F, 1.0F}, 0});
    boxes.push_back({{-4.0F, 2.4F, -1.0F}, {-3.6F, 3.0F, 1.0F}, 0});
    return boxes;
}

TEST(GpuGiProbeVolume, LightEntersARoomOnlyThroughItsOpening) {
    QUAT_REQUIRE_GPU(g);
    r::DirectionalLightParams light;
    light.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.2F, 0.2F, 0.2F, 0.0F}; // sky light outside too
    r::GiSettings off_settings = test_gi();
    off_settings.enabled = false;
    // Inside: the camera in the room, looking at its floor.
    const occ::Camera inside_cam = occ::look_at({0.0F, 2.0F, 2.5F}, {0.0F, 0.0F, -1.0F});
    // Outside: the same floor material 8 m from the box.
    const occ::Camera outside_cam = occ::look_at({0.0F, 2.0F, 14.0F}, {0.0F, 0.0F, 10.0F});
    // 0 closed room, 1 room with a window, 2 outside.
    float indirect[3] = {0.0F, 0.0F, 0.0F};
    for (int i = 0; i < 3; ++i) {
        const occ::Camera& cam = i < 2 ? inside_cam : outside_cam;
        const glm::vec3 point = i < 2 ? glm::vec3(0.0F, 0.0F, -1.0F) : glm::vec3(0.0F, 0.0F, 10.0F);
        auto scene = make_scene(*g, box_room(i == 1), {glm::vec3(0.7F)}, cam);
        ASSERT_OK(scene);
        auto passes = make_passes(*g);
        ASSERT_OK(passes);
        auto on = render(*g, *passes, *scene, light, test_gi(), 16);
        ASSERT_OK(on);
        auto off = render(*g, *passes, *scene, light, off_settings, 1);
        ASSERT_OK(off);
        // GI replaces the flat ambient: compare against the GI-off frame
        // without its ambient share (albedo x ambient).
        const glm::vec3 flat = glm::vec3(0.7F) * glm::vec3(light.ambient);
        const glm::vec3 direct = at(off->last, cam, point) - flat;
        indirect[i] = luminance(at(on->last, cam, point) - direct);
    }
    const auto values = [&] {
        return "closed " + std::to_string(indirect[0]) + " window " + std::to_string(indirect[1]) +
               " outside " + std::to_string(indirect[2]);
    };
    RecordProperty("indirect", values());
    ASSERT_GT(indirect[2], 0.0F);
    // Nothing leaks through closed walls...
    EXPECT_LT(indirect[0], 0.02F * indirect[2]) << values();
    // ...the window lets light in, but the room stays darker than outdoors.
    EXPECT_GT(indirect[1], 5.0F * indirect[0]) << values();
    EXPECT_LT(indirect[1], indirect[2]) << values();
}

// A scroll recycles probe slots: the probes entering must not inherit the
// light of the probes that left (the opposite side of the volume). The
// camera converges outside a closed room on a sunlit floor, then jumps
// inside, scrolling most slots; the room stays dark from the first frames
// on, as it does with no history at all.
TEST(GpuGiProbeVolume, ScrolledInProbesStartWithoutTheirSlotsHistory) {
    QUAT_REQUIRE_GPU(g);
    r::DirectionalLightParams light;
    light.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.2F, 0.2F, 0.2F, 0.0F};
    const occ::Camera outside_cam = occ::look_at({0.0F, 2.0F, 14.0F}, {0.0F, 0.0F, 10.0F});
    const occ::Camera inside_cam = occ::look_at({0.0F, 2.0F, 2.5F}, {0.0F, 0.0F, -1.0F});
    auto outside = make_scene(*g, box_room(false), {glm::vec3(0.7F)}, outside_cam);
    ASSERT_OK(outside);
    auto inside = make_scene(*g, box_room(false), {glm::vec3(0.7F)}, inside_cam);
    ASSERT_OK(inside);
    r::GiSettings gi = test_gi();
    gi.update_period = 1;
    r::GiSettings off = gi;
    off.enabled = false;
    const glm::vec3 floor_out(0.0F, 0.0F, 10.0F);
    const glm::vec3 floor_in(0.0F, 0.0F, -1.0F);
    const glm::vec3 flat = glm::vec3(0.7F) * glm::vec3(light.ambient);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    auto before = render(*g, *passes, *outside, light, gi, 16);
    ASSERT_OK(before);
    auto after = render(*g, *passes, *inside, light, gi, 2); // the same history
    ASSERT_OK(after);
    auto out_off = render(*g, *passes, *outside, light, off, 1);
    ASSERT_OK(out_off);
    auto in_off = render(*g, *passes, *inside, light, off, 1);
    ASSERT_OK(in_off);
    const float lit_outside = luminance(at(before->last, outside_cam, floor_out) -
                                        (at(out_off->last, outside_cam, floor_out) - flat));
    const float lit_inside = luminance(at(after->last, inside_cam, floor_in) -
                                       (at(in_off->last, inside_cam, floor_in) - flat));
    RecordProperty("inside_over_outside", std::to_string(lit_inside / lit_outside));
    ASSERT_GT(lit_outside, 0.0F);
    // The closed-room leak bound (LightEntersARoomOnlyThroughItsOpening).
    EXPECT_LT(lit_inside, 0.02F * lit_outside);
}

// A closed hall larger than the finest level's voxel volume (walls and
// roof only the coarser levels hold): the finest probes' rays continue into
// the coarser voxels where they leave their own, so they find the walls
// instead of the sky behind them, and the hall stays dark. Three levels, so
// the coarsest probes cover the walls (a hit beyond every level's probes
// takes the sky as its bounce).
TEST(GpuGiProbeVolume, RaysLeavingTheFineVoxelsSeeTheCoarserLevels) {
    QUAT_REQUIRE_GPU(g);
    r::GiSettings gi = test_gi();
    gi.cascades = 3;
    const occ::Camera cam = occ::look_at({0.0F, 3.0F, 6.0F}, {0.0F, 0.0F, 0.0F});
    // The walls and roof lie outside the finest voxel volume, inside the
    // second one, 2 m thick (two of its voxels).
    const r::VoxelVolume fine = r::voxel_volume_for(r::probe_grid_around(gi, cam.position));
    const glm::vec3 fine_hi = fine.min_corner() + glm::vec3(fine.dims) * fine.voxel_size;
    const float w = std::max(fine_hi.x, fine_hi.z) - cam.position.x + 2.0F; // half width
    const float h = fine_hi.y + 1.0F;                                         // roof height
    auto scene = make_scene(*g,
                            {{{-60.0F, -1.0F, -60.0F}, {60.0F, 0.0F, 60.0F}, 0},
                             {{-w - 2.0F, 0.0F, -w - 2.0F}, {-w, h, w + 2.0F}, 0},
                             {{w, 0.0F, -w - 2.0F}, {w + 2.0F, h, w + 2.0F}, 0},
                             {{-w, 0.0F, -w - 2.0F}, {w, h, -w}, 0},
                             {{-w, 0.0F, w}, {w, h, w + 2.0F}, 0},
                             {{-w - 2.0F, h, -w - 2.0F}, {w + 2.0F, h + 2.0F, w + 2.0F}, 0}},
                            {glm::vec3(0.7F)}, cam);
    ASSERT_OK(scene);
    const r::VoxelVolume coarse = r::voxel_volume_for(r::probe_grid_around(gi, cam.position, nullptr, 1));
    const glm::vec3 coarse_hi = coarse.min_corner() + glm::vec3(coarse.dims) * coarse.voxel_size;
    ASSERT_LT(w + 2.0F, std::min(coarse_hi.x, coarse_hi.z) - cam.position.x);
    ASSERT_LT(h + 2.0F, coarse_hi.y);
    r::DirectionalLightParams light;
    light.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.2F, 0.2F, 0.2F, 0.0F};
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    auto on = render(*g, *passes, *scene, light, gi, 16);
    ASSERT_OK(on);
    r::GiSettings off = gi;
    off.enabled = false;
    auto flat = render(*g, *passes, *scene, light, off, 1);
    ASSERT_OK(flat);
    // GI replaces the flat ambient's share: compare the indirect light
    // with it (the sun lights the floor directly in both frames).
    const glm::vec3 p(0.0F, 0.0F, 0.0F);
    const glm::vec3 ambient = glm::vec3(0.7F) * glm::vec3(light.ambient);
    const glm::vec3 direct = at(flat->last, cam, p) - ambient;
    const float ratio = luminance(at(on->last, cam, p) - direct) / luminance(ambient);
    RecordProperty("indirect_over_sky", std::to_string(ratio));
    EXPECT_LT(ratio, 0.1F); // the closed hall sees no sky
}

TEST(GpuGiProbeVolume, AMovedDrawRevoxelisesOnlyItsRegion) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = room_camera();
    auto scene = make_room(*g, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    const r::DirectionalLightParams light = room_sun();
    // A static scene voxelises once.
    ASSERT_OK(render(*g, *passes, *scene, light, test_gi(), 4));
    EXPECT_EQ(passes->tracer->voxelisations(), 1U);
    EXPECT_TRUE(passes->tracer->last_region().empty());
    // The red wall moves: only the voxels around its old and new footprint
    // are rebuilt.
    scene->models[1] = glm::translate(glm::mat4(1.0F), glm::vec3(0.5F, 0.0F, 0.0F));
    auto moved = render(*g, *passes, *scene, light, test_gi(), 16);
    ASSERT_OK(moved);
    EXPECT_EQ(passes->tracer->voxelisations(), 2U);
    // The frames after the move rebuild nothing.
    EXPECT_TRUE(passes->tracer->last_region().empty());
    // A fresh tracer voxelising the moved scene from scratch lights it the
    // same way.
    auto fresh_passes = make_passes(*g);
    ASSERT_OK(fresh_passes);
    auto fresh = render(*g, *fresh_passes, *scene, light, test_gi(), 16);
    ASSERT_OK(fresh);
    for (const glm::vec3 p : {glm::vec3(-4.4F, 0.0F, 0.0F), glm::vec3(0.0F, 0.0F, -2.0F),
                              glm::vec3(4.9F, 0.0F, 0.0F)}) {
        const float a = luminance(at(moved->last, cam, p));
        const float b = luminance(at(fresh->last, cam, p));
        EXPECT_NEAR(a / b, 1.0F, 0.03F) << "at " << p.x << "," << p.z;
    }
}

// Several draws can share a (mesh, material) key (InstancedMesh buckets
// split by LOD bias, an entity draw beside an InstancedMesh): a static
// scene with such duplicates still voxelises once.
TEST(GpuGiProbeVolume, DuplicateDrawKeysDoNotRevoxeliseAStaticScene) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = room_camera();
    auto scene = make_room(*g, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    // Two placements of the red wall's mesh, split into two draws.
    std::vector<r::DrawItem> items = scene->draws();
    items.push_back({&scene->meshes[1], &scene->materials[1],
                     glm::translate(glm::mat4(1.0F), glm::vec3(2.0F, 0.0F, 0.0F))});
    r::InstancedDrawList list = r::batch_draws(items);
    std::size_t split = list.draws.size();
    for (std::size_t i = 0; i < list.draws.size(); ++i) {
        if (list.draws[i].mesh == &scene->meshes[1] && list.draws[i].instance_count == 2) split = i;
    }
    ASSERT_LT(split, list.draws.size());
    r::InstancedDraw second = list.draws[split];
    list.draws[split].instance_count = 1;
    second.first_instance += 1;
    second.instance_count = 1;
    second.lod_bias = 1.0F;
    list.draws.push_back(second);
    r::GiSettings gi = test_gi();
    for (int f = 0; f < 4; ++f) {
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        const r::ProbeCascade& grid = passes->probes.place(gi, cam.position);
        r::VoxelSceneInputs in;
        in.draws = &list;
        ASSERT_OK(passes->tracer->prepare(graph, 0, grid, in));
        ASSERT_OK(graph.compile());
        ASSERT_OK(quat::test::submit_and_wait(g->device,
                                              [&](VkCommandBuffer cmd) { graph.execute(cmd); }));
    }
    EXPECT_EQ(passes->tracer->voxelisations(), 1U);
    EXPECT_TRUE(passes->tracer->last_region().empty());
}

TEST(GpuGiProbeVolume, DirtyRegionCoversOnlyTheMovedDraw) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = room_camera();
    auto scene = make_room(*g, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    const r::DirectionalLightParams light = room_sun();
    ASSERT_OK(render(*g, *passes, *scene, light, test_gi(), 2));
    scene->models[1] = glm::translate(glm::mat4(1.0F), glm::vec3(0.5F, 0.0F, 0.0F));
    ASSERT_OK(render(*g, *passes, *scene, light, test_gi(), 1));
    const r::VoxelRegion region = passes->tracer->last_region();
    const r::VoxelVolume& v = passes->tracer->volume();
    ASSERT_FALSE(region.empty());
    // It holds the wall's old and new footprint (x -6 .. -5.1)...
    const r::VoxelRegion wall = r::region_of_box(v, {-6.0F, 0.0F, -6.0F}, {-5.1F, 4.0F, 6.0F}, 0);
    EXPECT_TRUE(glm::all(glm::lessThanEqual(region.lo, wall.lo)));
    EXPECT_TRUE(glm::all(glm::greaterThanEqual(region.hi, wall.hi)));
    // ...and is a small part of the volume.
    const glm::ivec3 size = region.size();
    EXPECT_LT(size.x * size.y * size.z, v.voxel_count() / 10);
}

// A flat terrain tile far wider than the voxel volume (heights 0).
struct FlatTile {
    rhi::GpuImage          image;
    rhi::ImageView         view;
    r::TerrainHeightTile   tile;
};

std::expected<FlatTile, Error> make_flat_tile(quat::test::GpuContext& g, float size) {
    constexpr std::uint32_t res = 64;
    const std::vector<float> heights(res * res, 0.0F);
    FlatTile t;
    auto image = rhi::upload_device_image(g.allocator, g.transfer, heights.data(),
                                          heights.size() * sizeof(float), {res, res},
                                          VK_FORMAT_R32_SFLOAT);
    if (!image) return std::unexpected(image.error());
    t.image = std::move(*image);
    auto view = rhi::create_image_view(g.device.handle(), t.image.handle(), VK_FORMAT_R32_SFLOAT);
    if (!view) return std::unexpected(view.error());
    t.view = std::move(*view);
    t.tile.view = t.view.handle();
    t.tile.origin_xz = glm::vec2(-0.5F * size);
    t.tile.size_m = size;
    t.tile.resolution = res;
    return t;
}

// A wall standing on the terrain under a uniform sky: its lower hemisphere
// sees the ground (albedo x sky), not sky, out to the horizon — inside the
// voxel volume through the voxelised tile, beyond it through the far march.
// Without the tile the ground under the wall's view is open sky.
TEST(GpuGiProbeVolume, TerrainBeyondTheVoxelsDimsTheLowerHemisphere) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = occ::look_at({-4.0F, 2.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
    auto scene = make_scene(*g, {{{0.0F, 0.0F, -3.0F}, {0.4F, 3.0F, 3.0F}, 0}},
                            {glm::vec3(0.5F)}, cam);
    ASSERT_OK(scene);
    auto tile = make_flat_tile(*g, 800.0F);
    ASSERT_OK(tile);
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    const glm::vec3 p(0.0F, 1.0F, 0.0F); // the wall's -x face
    float lum[2] = {0.0F, 0.0F};
    for (int i = 0; i < 2; ++i) {
        auto passes = make_passes(*g);
        ASSERT_OK(passes);
        const std::span<const r::TerrainHeightTile> terrain =
            i == 1 ? std::span<const r::TerrainHeightTile>(&tile->tile, 1)
                   : std::span<const r::TerrainHeightTile>{};
        auto on = render(*g, *passes, *scene, light, test_gi(), 12, terrain);
        ASSERT_OK(on);
        lum[i] = luminance(at(on->last, cam, p));
    }
    // Sky all round: E / pi = 1. Over ground of albedo 0.28 lit by the
    // sky: about 0.5 + 0.5 x 0.28 = 0.64 of it.
    ASSERT_GT(lum[0], 0.0F);
    EXPECT_LT(lum[1] / lum[0], 0.8F) << lum[1] << " vs " << lum[0];
    EXPECT_GT(lum[1] / lum[0], 0.5F) << lum[1] << " vs " << lum[0];
}

} // namespace
