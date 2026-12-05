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
//   * The fade band, scrolled-in probes, amortised updates and the wall
//     base's continuity. The voxel scene's own tests are in
//     gi_voxel_scene_test.cpp; shared fixtures in gi_fixtures.hpp.

#include <algorithm>
#include <array>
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
#include "render/gi_fixtures.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

using namespace quat::test::gi;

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
                0.5F * passes->tracer->volume(0).voxel_size / gi.spacing_m(), 1e-6F);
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

// A grid-size change (an auto spacing pick: a finer lattice with more probes)
// builds new atlases and retires the old ones with the frames that may still
// read them: no device-wide wait, no use-after-free (the CI validation layer
// is the check for that), and the new cache lights the floor from black.
TEST(GpuGiProbeVolume, AGridSizeChangeRetiresTheOldAtlasesAndKeepsLighting) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = occ::look_at({0.0F, 3.0F, 6.0F}, {0.0F, 0.0F, 0.0F});
    auto scene = make_scene(*g, {{{-60.0F, -1.0F, -60.0F}, {60.0F, 0.0F, 60.0F}, 0}},
                            {glm::vec3(0.5F)}, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    const r::GiSettings coarse = test_gi();
    auto first = render(*g, *passes, *scene, light, coarse, 6);
    ASSERT_OK(first);
    const VkExtent3D before = passes->probes.irradiance_atlas()->extent();
    r::GiSettings fine = coarse;
    fine.probe_spacing_m = 0.75F;
    fine.probes_xz = 20;
    fine.probes_y = 10;
    // Back and forth across several frames in flight, each frame recorded
    // while earlier ones may still be reading the previous atlases.
    for (const r::GiSettings* s : std::array<const r::GiSettings*, 3>{&fine, &coarse, &fine}) {
        auto frames = render(*g, *passes, *scene, light, *s, 3);
        ASSERT_OK(frames);
    }
    const VkExtent3D after = passes->probes.irradiance_atlas()->extent();
    EXPECT_NE(before.width * before.height, after.width * after.height) << "the lattice was rebuilt";
    auto settled = render(*g, *passes, *scene, light, fine, 12);
    ASSERT_OK(settled);
    auto flat = [&] {
        r::GiSettings off = fine;
        off.enabled = false;
        return render(*g, *passes, *scene, light, off, 1);
    }();
    ASSERT_OK(flat);
    const glm::vec3 centre(0.0F, 0.0F, 0.0F);
    EXPECT_NEAR(luminance(at(settled->last, cam, centre)) / luminance(at(flat->last, cam, centre)), 1.0F,
                0.12F);
}

} // namespace
