// R15.1: the tier-0 tracer's voxel scene end to end: rays leaving the
// finest voxel level continue in the coarser ones, a static scene voxelises
// once (duplicated draw keys included), a moved draw re-voxelises only its
// region, the voxeliser's dispatch and conversion bounds hold for huge
// meshes and far triangles, and the terrain beyond the voxels darkens the
// lower hemisphere. Shared fixtures: gi_fixtures.hpp.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/rhi/gpu_allocator.hpp"
#include "engine/renderer/voxel_regions.hpp"
#include "render/gi_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/volume_readback.hpp"

namespace {

using namespace quat::test::gi;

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

// Bounds of the voxeliser's dispatch, with geometry only the tracer sees
// (the GBuffer draws the floor alone): a mesh past 65535 x 64 triangles is
// dispatched in chunks, so its last triangles (an 8 x 8 m ceiling over A)
// are voxelised; a 5 m strip at the same height over B whose ends lie
// 1e10 m away (beyond int range in voxels) is clamped before the int
// conversion, so it voxelises where it crosses the volume. Both shade the
// floor under them from the sky. (Lavapipe runs an oversized dispatch and
// saturates the conversion: under the validation layer, as CI runs it, the
// unsplit dispatch fails with VUID-vkCmdDispatch-groupCountX-00386.)
TEST(GpuGiProbeVolume, HugeMeshesAndFarTrianglesVoxelise) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = occ::look_at({0.0F, 3.0F, 3.0F}, {0.0F, 0.0F, -3.5F});
    auto visible = make_scene(*g, {{{-60.0F, -1.0F, -60.0F}, {60.0F, 0.0F, 60.0F}, 0}},
                              {glm::vec3(0.5F)}, cam);
    ASSERT_OK(visible);
    const auto quad = [](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        std::array<asset::Vertex, 4> v{};
        const std::array<glm::vec3, 4> p{a, b, c, d};
        for (std::size_t i = 0; i < 4; ++i) {
            v[i].position = p[i];
            v[i].normal = {0.0F, -1.0F, 0.0F};
        }
        return v;
    };
    // The ceiling over A: 65536 x 64 degenerate triangles, then the quad.
    constexpr std::size_t degenerate = std::size_t{65536} * 64;
    std::vector<std::uint32_t> indices(degenerate * 3, 0U);
    for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) indices.push_back(i);
    auto ceiling = quat::test::upload_mesh(
        *g, quad({-4, 3, -4}, {4, 3, -4}, {4, 3, 4}, {-4, 3, 4}), indices);
    ASSERT_OK(ceiling);
    // The strip over B (z -10..-5), its ends 1e10 m away along x.
    const std::array<std::uint32_t, 6> strip_indices{0, 1, 2, 0, 2, 3};
    auto strip = quat::test::upload_mesh(
        *g, quad({-1e10F, 3, -10}, {1e10F, 3, -10}, {1e10F, 3, -5}, {-1e10F, 3, -5}),
        strip_indices);
    ASSERT_OK(strip);
    std::vector<r::DrawItem> items = visible->draws();
    items.push_back({&*ceiling, &visible->materials[0], glm::mat4(1.0F)});
    items.push_back({&*strip, &visible->materials[0], glm::mat4(1.0F)});
    const r::InstancedDrawList voxel_draws = r::batch_draws(items);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    auto on = render(*g, *passes, *visible, light, test_gi(), 12, {}, &voxel_draws);
    ASSERT_OK(on);
    r::GiSettings off = test_gi();
    off.enabled = false;
    auto flat = render(*g, *passes, *visible, light, off, 1);
    ASSERT_OK(flat);
    const auto ratio = [&](const glm::vec3& p) {
        return luminance(at(on->last, cam, p)) / luminance(at(flat->last, cam, p));
    };
    const float under_ceiling = ratio({0.0F, 0.0F, 0.0F});
    const float under_strip = ratio({0.0F, 0.0F, -7.0F});
    RecordProperty("under_ceiling", std::to_string(under_ceiling));
    RecordProperty("under_strip", std::to_string(under_strip));
    // The ceiling hides the sky within 53 degrees of the zenith (64 % of the
    // cosine-weighted sky), the strip most of the sky along z.
    EXPECT_LT(under_ceiling, 0.6F);
    EXPECT_LT(under_strip, 0.75F);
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

// The resolved voxel scene itself, without the probes: every voxel that a
// face of the room's boxes passes through is solid (conservative
// voxelisation), and the red wall's voxels are red. Counted per face axis,
// so a failure names the orientation the voxeliser lost (#389: on an NVIDIA
// L4 the rays saw through walls).
TEST(GpuGiProbeVolume, VoxelsCoverEveryFaceOfTheRoom) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = room_camera();
    auto scene = make_room(*g, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    ASSERT_OK(render(*g, *passes, *scene, room_sun(), test_gi(), 1));
    const rhi::GpuImage* image = passes->tracer->albedo_volume();
    ASSERT_NE(image, nullptr);
    const r::VoxelVolume& v = passes->tracer->volume(0);
    int levels = 1;
    while (levels < r::k_max_cascades && passes->tracer->volume(levels).voxel_count() > 0) {
        ++levels;
    }
    const VkExtent3D extent{static_cast<std::uint32_t>(v.dims.x),
                            static_cast<std::uint32_t>(v.dims.y),
                            static_cast<std::uint32_t>(v.dims.z * levels)};
    auto bytes = quat::test::read_image_bytes(*g, image->handle(), extent, 4);
    ASSERT_OK(bytes);
    const auto texel = [&](const glm::ivec3& p) {
        // The images are toroidal (voxel_regions.hpp): the voxel's texel.
        const glm::ivec3 s = r::voxel_storage(v, p);
        const std::size_t i =
            (static_cast<std::size_t>(s.z) * static_cast<std::size_t>(v.dims.y) +
             static_cast<std::size_t>(s.y)) * static_cast<std::size_t>(v.dims.x) +
            static_cast<std::size_t>(s.x);
        const auto* t = reinterpret_cast<const std::uint8_t*>(bytes->data() + i * 4);
        return glm::ivec4(t[0], t[1], t[2], t[3]);
    };
    std::size_t solid_total = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(v.voxel_count()); ++i) {
        if (std::to_integer<int>((*bytes)[i * 4 + 3]) > 127) ++solid_total;
    }
    // Points on every face of every box, half a voxel apart.
    const std::array<Box, 4> boxes{{{{-6.0F, -0.5F, -6.0F}, {6.0F, 0.0F, 6.0F}, 0},
                                    {{-6.0F, 0.0F, -6.0F}, {-5.6F, 4.0F, 6.0F}, 1},
                                    {{5.6F, 0.0F, -6.0F}, {6.0F, 4.0F, 6.0F}, 2},
                                    {{-6.0F, 0.0F, -6.0F}, {6.0F, 4.0F, -5.6F}, 0}}};
    const float step = 0.5F * v.voxel_size;
    const glm::vec3 lo = v.min_corner();
    std::array<int, 3> tested{};
    std::array<int, 3> solid{};
    int red_tested = 0;
    int red = 0;
    for (std::size_t b = 0; b < boxes.size(); ++b) {
        const Box& box = boxes[b];
        for (int axis = 0; axis < 3; ++axis) {
            const int u = (axis + 1) % 3;
            const int w = (axis + 2) % 3;
            for (const float plane : {box.lo[axis], box.hi[axis]}) {
                for (float a = box.lo[u] + 0.5F * step; a < box.hi[u]; a += step) {
                    for (float c = box.lo[w] + 0.5F * step; c < box.hi[w]; c += step) {
                        glm::vec3 pt;
                        pt[axis] = plane;
                        pt[u] = a;
                        pt[w] = c;
                        // Inside the voxel (not on its boundary) the face passes through.
                        glm::vec3 cell = (pt - lo) / v.voxel_size;
                        cell[axis] = std::floor(cell[axis] + (plane == box.lo[axis] ? 0.01F : -0.01F));
                        const glm::ivec3 p(glm::floor(cell));
                        if (glm::any(glm::lessThan(p, glm::ivec3(0))) ||
                            glm::any(glm::greaterThanEqual(p, v.dims))) {
                            continue;
                        }
                        const glm::ivec4 t = texel(p);
                        ++tested[static_cast<std::size_t>(axis)];
                        if (t.a > 127) ++solid[static_cast<std::size_t>(axis)];
                        // The red wall's inner face, two voxels clear of the
                        // white floor and back wall (shared voxels average).
                        const bool clear_of_corners = pt.y > 2.0F * v.voxel_size &&
                                                      pt.z > -5.6F + 2.0F * v.voxel_size;
                        if (b == 1 && plane == box.hi[axis] && axis == 0 && clear_of_corners) {
                            ++red_tested;
                            if (t.a > 127 && t.r > 2 * t.g) ++red;
                        }
                    }
                }
            }
        }
    }
    const std::string summary =
        std::format("solid voxels {} of {}; face voxels solid x {}/{} y {}/{} z {}/{}; "
                    "red wall {}/{}",
                    solid_total, v.voxel_count(), solid[0], tested[0], solid[1], tested[1],
                    solid[2], tested[2], red, red_tested);
    RecordProperty("summary", summary);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        ASSERT_GT(tested[axis], 0) << summary;
        EXPECT_EQ(solid[axis], tested[axis]) << "axis " << axis << ": " << summary;
    }
    ASSERT_GT(red_tested, 0) << summary;
    EXPECT_EQ(red, red_tested) << summary;
}

// The cache under a uniform sky (radiance 1) around a lone wall of albedo
// 0.5: every atlas texel stays finite, irradiance (E / pi) within the sky's
// [0, 1] plus the wall's bounce, and the wall is lit. Summarised per atlas,
// so a failure shows whether the cache or the lighting pass's read of it
// went wrong. On an NVIDIA L4 the atlases were right but the wall was black:
// the lighting pass found every probe around it in the wrong slot (a signed
// `%` of a negative cascade base; lib/int_mod.slang, #389).
TEST(GpuGiProbeVolume, UniformSkyAtlasesStayFiniteAndBounded) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = occ::look_at({-4.0F, 2.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
    auto scene = make_scene(*g, {{{0.0F, 0.0F, -3.0F}, {0.4F, 3.0F, 3.0F}, 0}},
                            {glm::vec3(0.5F)}, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    auto on = render(*g, *passes, *scene, light, test_gi(), 12);
    ASSERT_OK(on);
    const glm::vec3 wall = glm::vec3(at(on->last, cam, {0.0F, 1.0F, 0.0F}));
    struct Stats {
        std::size_t texels = 0, non_finite = 0;
        glm::vec4   lo{1e30F}, hi{-1e30F}, sum{0.0F};
    };
    const auto stats_of = [&](const rhi::GpuImage* image, int channels) -> Stats {
        Stats st;
        if (image == nullptr) return st;
        std::vector<glm::vec4> texels;
        if (channels == 4) {
            auto t = quat::test::read_rgba16f_volume(*g, image->handle(), image->extent());
            if (t) texels = std::move(*t);
        } else {
            auto bytes = quat::test::read_image_bytes(*g, image->handle(), image->extent(), 4);
            if (bytes) {
                for (std::size_t i = 0; i + 4 <= bytes->size(); i += 4) {
                    std::uint16_t h[2];
                    std::memcpy(h, bytes->data() + i, 4);
                    texels.emplace_back(glm::unpackHalf1x16(h[0]), glm::unpackHalf1x16(h[1]),
                                        0.0F, 0.0F);
                }
            }
        }
        for (const glm::vec4& t : texels) {
            ++st.texels;
            if (!std::isfinite(t.x) || !std::isfinite(t.y) || !std::isfinite(t.z) ||
                !std::isfinite(t.w)) {
                ++st.non_finite;
                continue;
            }
            st.lo = glm::min(st.lo, t);
            st.hi = glm::max(st.hi, t);
            st.sum += t;
        }
        return st;
    };
    const Stats irr = stats_of(passes->probes.irradiance_atlas(), 4);
    const Stats vis = stats_of(passes->probes.visibility_atlas(), 2);
    const Stats data = stats_of(passes->probes.probe_data_atlas(), 4);
    const auto fmt = [](const char* name, const Stats& st) {
        const glm::vec4 mean = st.sum / std::max<float>(1.0F, static_cast<float>(st.texels));
        return std::format("{}: {} texels, {} non-finite, min ({:.4g} {:.4g} {:.4g} {:.4g}) "
                           "max ({:.4g} {:.4g} {:.4g} {:.4g}) mean ({:.4g} {:.4g} {:.4g} {:.4g})",
                           name, st.texels, st.non_finite, st.lo.x, st.lo.y, st.lo.z, st.lo.w,
                           st.hi.x, st.hi.y, st.hi.z, st.hi.w, mean.x, mean.y, mean.z, mean.w);
    };
    const std::string summary = std::format("wall ({:.4g} {:.4g} {:.4g}); {}; {}; {}", wall.x,
                                            wall.y, wall.z, fmt("irradiance", irr),
                                            fmt("visibility", vis), fmt("probe data", data));
    RecordProperty("summary", summary);
    ASSERT_GT(irr.texels, 0U) << summary;
    EXPECT_EQ(irr.non_finite, 0U) << summary;
    EXPECT_EQ(vis.non_finite, 0U) << summary;
    EXPECT_EQ(data.non_finite, 0U) << summary;
    EXPECT_GE(irr.lo.x, 0.0F) << summary;
    EXPECT_LE(irr.hi.x, 1.6F) << summary;
    EXPECT_GT(wall.x, 0.0F) << summary;
}

// Probes touching a surface (lib/gi_voxels.slang, VOXEL_PLANE_EPSILON). The
// underside of a slab sits 2 / 255 of a voxel above a row of probe lattice
// points (y = 1.5 m, level 0), its top 0.7 m higher so the probes' voxel
// holds the underside alone (a coherent plane): inside that voxel, in front of the
// stored plane by more than its storage error (~1.5 / 255 here) but less
// than the epsilon. Counts the probes of that row still touching the slab:
// active and not relocated at least a tenth of a spacing below it.
struct TouchCount {
    int         under = 0;
    int         touching = 0;
    std::string where;
};
std::expected<TouchCount, Error> probes_touching_a_slab(quat::test::GpuContext& gc,
                                                        bool relocation) {
    auto* g = &gc;
    const occ::Camera cam = occ::look_at({0.0F, 0.5F, 4.0F}, {0.0F, 0.5F, 0.0F});
    r::GiSettings gi = test_gi();
    gi.relocation = relocation;
    const float voxel = gi.probe_spacing_m / 3.0F; // voxel_volume_for: spacing / 3
    const float lattice_y = gi.probe_spacing_m;     // a probe row at y = 1.5 m
    const float gap = 2.0F / 255.0F * voxel;
    auto scene = make_scene(*g,
                            {{{-9.0F, lattice_y + gap, -9.0F}, {9.0F, lattice_y + 0.7F, 9.0F}, 0}},
                            {glm::vec3(0.5F)}, cam);
    if (!scene) return std::unexpected(scene.error());
    auto passes = make_passes(*g);
    if (!passes) return std::unexpected(passes.error());
    r::DirectionalLightParams light;
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {1.0F, 1.0F, 1.0F, 0.0F};
    if (auto rr = render(*g, *passes, *scene, light, gi, 4); !rr) return std::unexpected(rr.error());
    if (std::abs(passes->tracer->volume(0).voxel_size - voxel) > 1e-6F) {
        return std::unexpected(Error{"the test assumes level-0 voxels of a third of the spacing"});
    }
    const rhi::GpuImage* image = passes->probes.probe_data_atlas();
    if (image == nullptr) return std::unexpected(Error{"no probe data atlas"});
    auto data = quat::test::read_rgba16f_volume(*g, image->handle(), image->extent());
    if (!data) return std::unexpected(data.error());
    const r::ProbeCascade& cascade = passes->probes.cascade();
    const r::ProbeGrid& grid = cascade.finest();
    const glm::ivec3 n = grid.counts;
    int under = 0;
    int active = 0;
    std::string where;
    for (int z = 0; z < n.z; ++z) {
        for (int y = 0; y < n.y; ++y) {
            for (int x = 0; x < n.x; ++x) {
                const glm::ivec3 local(x, y, z);
                const glm::vec3 w = glm::vec3(grid.base + local) * grid.spacing;
                if (std::abs(w.y - lattice_y) > 1e-3F || std::abs(w.x) > 6.0F ||
                    std::abs(w.z) > 6.0F) {
                    continue;
                }
                // The probe's slot and atlas texel (probe_slot_of_local, probe_tile).
                const glm::ivec3 slot = ((grid.base + local) % n + n) % n;
                const std::size_t texel = static_cast<std::size_t>(slot.z) * image->extent().width +
                                          static_cast<std::size_t>(slot.x + n.x * slot.y);
                ++under;
                const glm::vec4 d = (*data)[texel];
                // Still touching the slab: active and not moved clearly below it.
                const float drop = -d.y * grid.spacing;
                if (d.w < 0.5F && drop < 0.1F * grid.spacing) {
                    ++active;
                    if (where.size() < 200) {
                        where += std::format(" ({:g},{:g},{:g}) moved {:.2f} m", w.x, w.y, w.z, -drop);
                    }
                }
            }
        }
    }
    if (under == 0) return std::unexpected(Error{"no probe under the slab"});
    return TouchCount{under, active, where};
}

// Without relocation the on-surface rule alone decides: the touching probes
// read as inside and are switched off. Without the rule they read as in
// front of a surface millimetres away and stay on, seeing the slab's back
// half (72 of 72; lavapipe already rounded the exactly-on-surface case to
// inside, so the offset makes the rule observable there; #389).
TEST(GpuGiProbeVolume, AProbeTouchingASurfaceIsSwitchedOff) {
    QUAT_REQUIRE_GPU(g);
    auto c = probes_touching_a_slab(*g, false);
    ASSERT_OK(c);
    EXPECT_EQ(c->touching, 0) << c->touching << " of " << c->under
                              << " probes touching the slab stayed on:" << c->where;
}

// With relocation (the default) every touching probe ends up switched off or
// moved off the surface: a move past the offset limit is clamped, not
// dropped (#413), so none stays buried.
TEST(GpuGiProbeVolume, AProbeTouchingASurfaceIsMovedOffOrSwitchedOff) {
    QUAT_REQUIRE_GPU(g);
    auto c = probes_touching_a_slab(*g, true);
    ASSERT_OK(c);
    EXPECT_EQ(c->touching, 0) << c->touching << " of " << c->under
                              << " probes still touch the slab:" << c->where;
}

} // namespace
