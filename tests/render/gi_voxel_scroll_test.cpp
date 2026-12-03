// R15.2 (#344): the GI voxel scene scrolls toroidally. A camera move
// re-voxelises only the slabs that entered each level; after any walk of
// scrolls, moving objects and streaming terrain, the incrementally kept
// volume equals one voxelised from scratch where the camera now stands,
// voxel for voxel (voxel corners come from absolute lattice coordinates, so
// the two are bit-identical, not merely close).

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/voxel_regions.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/gi_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/volume_readback.hpp"

namespace {

using namespace quat::test::gi;

// One prepare() of `tracer` for `cascade`.
std::expected<void, Error> prepare(quat::test::GpuContext& g, r::VoxelTracer& tracer,
                                   const r::ProbeCascade& cascade, const r::InstancedDrawList& draws,
                                   std::span<const r::TerrainHeightTile> terrain = {}) {
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    r::VoxelSceneInputs in;
    in.draws = &draws;
    in.terrain = terrain;
    if (auto ok = tracer.prepare(graph, 0, cascade, in); !ok) return std::unexpected(ok.error());
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); });
    if (!done) return std::unexpected(done.error());
    return {};
}

// One prepare() of `tracer` for the cascade around `camera` (scrolling from
// `previous` as the probe volume would: only past 0.75 of a spacing).
std::expected<r::ProbeCascade, Error> voxelise(quat::test::GpuContext& g, r::VoxelTracer& tracer,
                                               const r::GiSettings& s, const glm::vec3& camera,
                                               const r::ProbeCascade* previous,
                                               const r::InstancedDrawList& draws,
                                               std::span<const r::TerrainHeightTile> terrain = {}) {
    const r::ProbeCascade cascade = r::probe_cascade_around(s, camera, previous);
    if (auto ok = prepare(g, tracer, cascade, draws, terrain); !ok) return std::unexpected(ok.error());
    return cascade;
}

std::expected<std::unique_ptr<r::VoxelTracer>, Error> make_tracer(quat::test::GpuContext& g) {
    return r::VoxelTracer::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
}

// The resolved albedo and surface volumes (every level), as bytes.
std::expected<std::vector<std::byte>, Error> volumes(quat::test::GpuContext& g,
                                                        const r::VoxelTracer& tracer) {
    std::vector<std::byte> out;
    for (const rhi::GpuImage* image : {tracer.albedo_volume(), tracer.position_volume()}) {
        if (image == nullptr) return std::unexpected(Error{"no voxel volume"});
        auto bytes = quat::test::read_image_bytes(g, image->handle(), image->extent(), 4);
        if (!bytes) return std::unexpected(bytes.error());
        out.insert(out.end(), bytes->begin(), bytes->end());
    }
    return out;
}

// A scene filling every level's voxel volume (the coarsest is 144 m across
// at test_gi()'s settings), so every slab a scroll brings in holds
// geometry: a 200 m floor, a wall, a free box that moves and a 12 x 12
// grid of cubes of one mesh (an instanced batch, whose instances the
// voxeliser culls against the clip boxes) of varying heights.
struct ScrollScene {
    Scene                          scene;
    asset::MeshAsset               cube;
    std::vector<glm::mat4>         cubes;
    [[nodiscard]] std::vector<r::DrawItem> items() const {
        std::vector<r::DrawItem> out = scene.draws();
        for (const glm::mat4& m : cubes) out.push_back({&cube, &scene.materials[1], m});
        return out;
    }
};

std::expected<ScrollScene, Error> make_scroll_scene(quat::test::GpuContext& g) {
    ScrollScene s;
    auto scene = make_scene(g,
                            {{{-100.0F, -0.5F, -100.0F}, {100.0F, 0.0F, 100.0F}, 0},
                             {{-12.0F, 0.0F, -12.0F}, {-11.6F, 5.0F, 12.0F}, 1},
                             {{4.0F, 0.0F, -2.0F}, {5.0F, 3.0F, 6.0F}, 2},
                             {{-1.0F, 0.0F, -1.0F}, {0.0F, 1.0F, 0.0F}, 1}},
                            {glm::vec3(0.8F), glm::vec3(0.8F, 0.2F, 0.1F), glm::vec3(0.1F, 0.7F, 0.2F)},
                            occ::look_at({0.0F, 2.0F, 6.0F}, {0.0F, 0.5F, 0.0F}));
    if (!scene) return std::unexpected(scene.error());
    s.scene = std::move(*scene);
    auto cube = occ::upload_box(g, {-0.5F, -0.5F, -0.5F}, {0.5F, 0.5F, 0.5F});
    if (!cube) return std::unexpected(cube.error());
    s.cube = std::move(*cube);
    for (int z = 0; z < 12; ++z) {
        for (int x = 0; x < 12; ++x) {
            const float h = 1.0F + static_cast<float>((x * 7 + z * 3) % 5);
            // Spacings that divide no level's extent (36, 72, 144 m), and a
            // jitter: a periodic grid would wrap onto itself in the toroidal
            // images, and stale voxels would match fresh ones by chance.
            const auto jitter = static_cast<float>((x * 5 + z * 11) % 7) * 0.9F;
            const glm::vec3 at{-66.0F + 11.3F * static_cast<float>(x) + jitter, 0.5F * h,
                               -64.0F + 10.7F * static_cast<float>(z) - 0.6F * jitter};
            s.cubes.push_back(glm::scale(glm::translate(glm::mat4(1.0F), at),
                                         glm::vec3(1.0F + 0.3F * static_cast<float>(x % 3), h, 1.5F)));
        }
    }
    return s;
}

TEST(GpuGiVoxelScroll, AScrollRevoxelisesOnlyTheSlabsThatEntered) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_scroll_scene(*g);
    ASSERT_OK(scene);
    const r::InstancedDrawList draws = r::batch_draws(scene->items());
    auto tracer = make_tracer(*g);
    ASSERT_OK(tracer);
    const r::GiSettings s = test_gi();
    glm::vec3 camera{0.0F, 2.0F, 0.0F};
    auto cascade = voxelise(*g, **tracer, s, camera, nullptr, draws);
    ASSERT_OK(cascade);
    // Along x, then along all three axes at once, then backwards.
    for (const glm::vec3 step : {glm::vec3(2.0F, 0.0F, 0.0F), glm::vec3(-1.7F, 1.6F, 2.4F),
                                 glm::vec3(-3.1F, -1.6F, -2.9F)}) {
        std::array<r::VoxelVolume, r::k_max_cascades> before{};
        for (int l = 0; l < cascade->count; ++l) before[static_cast<std::size_t>(l)] = (*tracer)->volume(l);
        camera += step;
        const r::ProbeCascade previous = *cascade;
        cascade = voxelise(*g, **tracer, s, camera, &previous, draws);
        ASSERT_OK(cascade);
        bool scrolled = false;
        for (int l = 0; l < cascade->count; ++l) {
            const r::VoxelVolume& now = (*tracer)->volume(l);
            const std::vector<r::VoxelRegion> want = r::scroll_slabs(before[static_cast<std::size_t>(l)], now);
            const std::span<const r::VoxelRegion> got = (*tracer)->last_regions(l);
            ASSERT_EQ(got.size(), want.size()) << "level " << l;
            int rebuilt = 0;
            for (std::size_t i = 0; i < want.size(); ++i) {
                EXPECT_EQ(got[i].lo, want[i].lo) << "level " << l << " slab " << i;
                EXPECT_EQ(got[i].hi, want[i].hi) << "level " << l << " slab " << i;
                const glm::ivec3 n = got[i].size();
                rebuilt += n.x * n.y * n.z;
            }
            // A move of a voxel or a few rebuilds a sliver of the level.
            EXPECT_LT(rebuilt, now.voxel_count() / 2) << "level " << l;
            scrolled = scrolled || !want.empty();
        }
        EXPECT_TRUE(scrolled);
    }
    // Standing still: nothing.
    const r::ProbeCascade previous = *cascade;
    ASSERT_OK(voxelise(*g, **tracer, s, camera, &previous, draws));
    for (int l = 0; l < cascade->count; ++l) EXPECT_TRUE((*tracer)->last_regions(l).empty());
}

// Texels (4 bytes each) in which two read-backs differ, and texels solid in
// the second.
struct Comparison {
    std::size_t differ = 0;
    std::size_t solid = 0;
};

Comparison compare(const std::vector<std::byte>& a, const std::vector<std::byte>& b) {
    Comparison c;
    for (std::size_t i = 0; i + 3 < std::min(a.size(), b.size()); i += 4) {
        c.differ += (a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2] ||
                     a[i + 3] != b[i + 3])
                        ? 1
                        : 0;
        c.solid += b[i + 3] != std::byte{0} ? 1 : 0;
    }
    return c;
}

TEST(GpuGiVoxelScroll, ScrolledVoxelsEqualAFreshVoxelisation) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_scroll_scene(*g);
    ASSERT_OK(scene);
    auto incremental = make_tracer(*g);
    ASSERT_OK(incremental);
    const r::GiSettings s = test_gi();
    // A fixed-seed walk: steps of up to a spacing and a half on every axis
    // (scrolls along any mix of axes, either way), the free box and one
    // instanced cube moving every third step. After every step the kept
    // volume must equal one voxelised from scratch for the same cascade.
    std::mt19937 rng(20261203U);
    std::uniform_real_distribution<float> step(-2.2F, 2.2F);
    glm::vec3 camera{0.0F, 2.0F, 0.0F};
    std::optional<r::ProbeCascade> cascade;
    int scrolls = 0;
    for (int i = 0; i < 14; ++i) {
        if (i % 3 == 2) {
            scene->scene.models[3] = glm::translate(glm::mat4(1.0F), glm::vec3(step(rng), 0.0F, step(rng)));
            scene->cubes[2] = glm::translate(glm::mat4(1.0F), glm::vec3(step(rng), 0.5F, -4.0F));
        }
        const r::InstancedDrawList draws = r::batch_draws(scene->items());
        auto c = voxelise(*g, **incremental, s, camera, cascade ? &*cascade : nullptr, draws);
        ASSERT_OK(c);
        if (cascade && cascade->finest().base != c->finest().base) ++scrolls;
        cascade = *c;
        auto fresh = make_tracer(*g);
        ASSERT_OK(fresh);
        ASSERT_OK(prepare(*g, **fresh, *c, draws));
        for (int l = 0; l < c->count; ++l) ASSERT_EQ((*incremental)->volume(l), (*fresh)->volume(l));
        auto a = volumes(*g, **incremental);
        ASSERT_OK(a);
        auto b = volumes(*g, **fresh);
        ASSERT_OK(b);
        ASSERT_EQ(a->size(), b->size());
        const Comparison cmp = compare(*a, *b);
        EXPECT_GT(cmp.solid, 1000U) << "the scene fills the volume";
        EXPECT_EQ(cmp.differ, 0U) << "texels differing from a fresh voxelisation after step " << i;
        camera += glm::vec3(step(rng), 0.5F * step(rng), step(rng));
    }
    EXPECT_GE(scrolls, 8) << "the walk scrolls the finest level";
}

// A flat terrain tile of `size` metres at `origin` (heights 0).
struct Tile {
    rhi::GpuImage        image;
    rhi::ImageView       view;
    r::TerrainHeightTile tile;
};

std::expected<Tile, Error> flat_tile(quat::test::GpuContext& g, glm::vec2 origin, float size) {
    constexpr std::uint32_t res = 16;
    const std::vector<float> heights(res * res, 0.25F);
    Tile t;
    auto image = rhi::upload_device_image(g.allocator, g.transfer, heights.data(),
                                          heights.size() * sizeof(float), {res, res},
                                          VK_FORMAT_R32_SFLOAT);
    if (!image) return std::unexpected(image.error());
    t.image = std::move(*image);
    auto view = rhi::create_image_view(g.device.handle(), t.image.handle(), VK_FORMAT_R32_SFLOAT);
    if (!view) return std::unexpected(view.error());
    t.view = std::move(*view);
    t.tile.view = t.view.handle();
    t.tile.origin_xz = origin;
    t.tile.size_m = size;
    t.tile.min_height = 0.25F;
    t.tile.max_height = 0.25F;
    t.tile.resolution = res;
    return t;
}

TEST(GpuGiVoxelScroll, AStreamedInTerrainTileRevoxelisesOnlyItsFootprint) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_scroll_scene(*g);
    ASSERT_OK(scene);
    const r::InstancedDrawList draws = r::batch_draws(scene->items());
    auto near = flat_tile(*g, {-8.0F, -8.0F}, 8.0F);
    ASSERT_OK(near);
    auto streamed = flat_tile(*g, {2.0F, 2.0F}, 4.0F);
    ASSERT_OK(streamed);
    const std::vector<r::TerrainHeightTile> one{near->tile};
    const std::vector<r::TerrainHeightTile> two{near->tile, streamed->tile};
    auto tracer = make_tracer(*g);
    ASSERT_OK(tracer);
    r::GiSettings s = test_gi();
    s.cascades = 1;
    const glm::vec3 camera{0.0F, 2.0F, 0.0F};
    auto cascade = voxelise(*g, **tracer, s, camera, nullptr, draws, one);
    ASSERT_OK(cascade);
    const r::ProbeCascade previous = *cascade;
    ASSERT_OK(voxelise(*g, **tracer, s, camera, &previous, draws, two));
    // One box: the new tile's footprint (a voxel of margin), not the volume.
    const r::VoxelVolume& v = (*tracer)->volume();
    const std::span<const r::VoxelRegion> regions = (*tracer)->last_regions();
    ASSERT_EQ(regions.size(), 1U);
    const r::VoxelRegion want =
        r::region_in(v, r::voxel_box_of(v, {2.0F, 0.25F, 2.0F}, {6.0F, 0.25F, 6.0F}, 1));
    EXPECT_EQ(regions[0].lo, want.lo);
    EXPECT_EQ(regions[0].hi, want.hi);
    // And the result equals a fresh voxelisation with both tiles.
    auto fresh = make_tracer(*g);
    ASSERT_OK(fresh);
    ASSERT_OK(prepare(*g, **fresh, previous, draws, two));
    auto a = volumes(*g, **tracer);
    ASSERT_OK(a);
    auto b = volumes(*g, **fresh);
    ASSERT_OK(b);
    EXPECT_EQ(*a, *b);
}

} // namespace
