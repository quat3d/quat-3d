// R15.2 (#344): the GI voxel scene scrolls toroidally. A camera move
// re-voxelises only the slabs that entered each level; after any walk of
// scrolls, moving objects and streaming terrain, the incrementally kept
// volume equals one voxelised from scratch where the camera now stands,
// voxel for voxel (voxel corners come from absolute lattice coordinates, so
// the two are bit-identical, not merely close).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/instanced_mesh.hpp"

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

// The four resolved volumes (every level), as bytes: albedo (its first
// `albedo` bytes, whose alpha says solid), surface position, normal and
// emission (#501: all of them go through the same clip ownership).
struct VolumeBytes {
    std::vector<std::byte> bytes;
    std::size_t            albedo = 0;
    std::size_t            emissive = 0; // emission texels that are not black
    [[nodiscard]] bool operator==(const VolumeBytes&) const = default;
};

std::expected<VolumeBytes, Error> volumes(quat::test::GpuContext& g, const r::VoxelTracer& tracer) {
    struct Source {
        const rhi::GpuImage* image;
        std::uint32_t        texel_bytes;
    };
    VolumeBytes out;
    const std::array<Source, 4> sources{{{tracer.albedo_volume(), 4},
                                         {tracer.position_volume(), 4},
                                         {tracer.normal_volume(), 4},
                                         {tracer.emission_volume(), 8}}};
    for (const Source& src : sources) {
        if (src.image == nullptr) return std::unexpected(Error{"no voxel volume"});
        auto bytes = quat::test::read_image_bytes(g, src.image->handle(), src.image->extent(),
                                                  src.texel_bytes);
        if (!bytes) return std::unexpected(bytes.error());
        if (out.albedo == 0) out.albedo = bytes->size();
        if (src.texel_bytes == 8) { // emission: RGBA16F, 8 bytes a texel
            for (std::size_t i = 0; i + 7 < bytes->size(); i += 8) {
                bool lit = false;
                for (std::size_t k = 0; k < 6; ++k) lit = lit || (*bytes)[i + k] != std::byte{0};
                out.emissive += lit ? 1 : 0;
            }
        }
        out.bytes.insert(out.bytes.end(), bytes->begin(), bytes->end());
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
    // One cube of the grid glows (#501): emission goes through the same
    // clip ownership as albedo, and a walk that never voxelised any would
    // compare an all-zero volume.
    asset::MaterialAsset           glow;
    static constexpr std::size_t   k_glowing_cube = 78; // x 6, z 6: by the origin, in every level
    std::vector<glm::mat4>         cubes;
    [[nodiscard]] std::vector<r::DrawItem> items() const {
        std::vector<r::DrawItem> out = scene.draws();
        for (std::size_t i = 0; i < cubes.size(); ++i) {
            out.push_back({&cube, i == k_glowing_cube ? &glow : &scene.materials[1], cubes[i]});
        }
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
    asset::PbrMaterialParams glowing;
    glowing.base_color_factor = {0.8F, 0.2F, 0.1F, 1.0F};
    glowing.metallic_factor = 0.0F;
    glowing.roughness_factor = 1.0F;
    glowing.emissive_factor = {3.0F, 1.5F, 0.5F, 0.0F};
    auto glow = asset::upload_material(glowing, asset::MaterialTextures{}, g.allocator, g.transfer);
    if (!glow) return std::unexpected(glow.error());
    s.glow = std::move(*glow);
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

// 4-byte words in which two read-backs differ, and texels solid in the
// second.
struct Comparison {
    std::size_t differ = 0;
    std::size_t solid = 0;
};

Comparison compare(const VolumeBytes& va, const VolumeBytes& vb) {
    const std::vector<std::byte>& a = va.bytes;
    const std::vector<std::byte>& b = vb.bytes;
    Comparison c;
    for (std::size_t i = 0; i + 3 < std::min(a.size(), b.size()); i += 4) {
        c.differ += (a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2] ||
                     a[i + 3] != b[i + 3])
                        ? 1
                        : 0;
        // Solid voxels: the albedo's alpha (the volumes' first section).
        if (i < vb.albedo) c.solid += b[i + 3] != std::byte{0} ? 1 : 0;
    }
    return c;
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

// A terrain tile of `size` metres at `origin` whose heights (base_y 0)
// follow `height(world xz)` at the texel centres.
template <typename Height>
std::expected<Tile, Error> sloped_tile(quat::test::GpuContext& g, glm::vec2 origin, float size,
                                       std::uint32_t res, Height height) {
    std::vector<float> heights(static_cast<std::size_t>(res) * res);
    Tile t;
    t.tile.min_height = 1e30F;
    t.tile.max_height = -1e30F;
    for (std::uint32_t y = 0; y < res; ++y) {
        for (std::uint32_t x = 0; x < res; ++x) {
            const glm::vec2 xz = origin + (glm::vec2(x, y) + 0.5F) * (size / static_cast<float>(res));
            const float h = height(xz);
            heights[static_cast<std::size_t>(y) * res + x] = h;
            t.tile.min_height = std::min(t.tile.min_height, h);
            t.tile.max_height = std::max(t.tile.max_height, h);
        }
    }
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
    t.tile.resolution = res;
    return t;
}

TEST(GpuGiVoxelScroll, ScrolledVoxelsEqualAFreshVoxelisation) {
    QUAT_REQUIRE_GPU(g);
    auto scene = make_scroll_scene(*g);
    ASSERT_OK(scene);
    auto incremental = make_tracer(*g);
    ASSERT_OK(incremental);
    const r::GiSettings s = test_gi();
    // Sloped terrain over every level (a constant height would hide errors
    // in a box's y range): 3 x 3 tiles of 48 m, one continuous rolling
    // surface from 4 m below the floor to 5 m above it.
    const auto rolling = [](glm::vec2 p) {
        return 0.5F + 0.03F * p.x + 0.02F * p.y + 2.0F * std::sin(0.21F * p.x) * std::cos(0.17F * p.y);
    };
    std::vector<Tile> tiles;
    for (int tz = -1; tz <= 1; ++tz) {
        for (int tx = -1; tx <= 1; ++tx) {
            auto t = sloped_tile(*g, {48.0F * static_cast<float>(tx) - 24.0F,
                                      48.0F * static_cast<float>(tz) - 24.0F},
                                 48.0F, 32, rolling);
            ASSERT_OK(t);
            tiles.push_back(std::move(*t));
        }
    }
    std::optional<Tile> streamed;
    bool streamed_on_a_scroll = false;
    // A fixed-seed walk: steps of up to a spacing and a half on every axis
    // (scrolls along any mix of axes, either way), the free box and one
    // instanced cube moving every third step. A rippled tile streams in
    // under the camera on the first step from the sixth that scrolls (its
    // change box overlaps the slabs). After every step the kept volume must
    // equal one voxelised from scratch for the same cascade.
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
        const r::ProbeCascade coming =
            r::probe_cascade_around(s, camera, cascade ? &*cascade : nullptr);
        if (!streamed && i >= 6 && cascade && coming.finest().base != cascade->finest().base) {
            // 40 m around the camera: past the finest volume's faces (36 m
            // across), so its change box overlaps that level's slabs, where
            // it crosses the floor (voxels holding both a mesh and the
            // terrain: one built twice would weigh the terrain double).
            const glm::vec2 at{camera.x - 20.0F, camera.z - 20.0F};
            auto t = sloped_tile(*g, at, 40.0F, 40, [&](glm::vec2 p) {
                return 0.4F + 0.9F * std::sin(0.37F * (p.x - at.x)) + 0.6F * std::cos(0.29F * (p.y - at.y));
            });
            ASSERT_OK(t);
            streamed = std::move(*t);
            streamed_on_a_scroll = true;
        }
        std::vector<r::TerrainHeightTile> terrain;
        for (const Tile& t : tiles) terrain.push_back(t.tile);
        if (streamed) terrain.push_back(streamed->tile);
        auto c = voxelise(*g, **incremental, s, camera, cascade ? &*cascade : nullptr, draws, terrain);
        ASSERT_OK(c);
        if (cascade && cascade->finest().base != c->finest().base) ++scrolls;
        cascade = *c;
        auto fresh = make_tracer(*g);
        ASSERT_OK(fresh);
        ASSERT_OK(prepare(*g, **fresh, *c, draws, terrain));
        for (int l = 0; l < c->count; ++l) ASSERT_EQ((*incremental)->volume(l), (*fresh)->volume(l));
        auto a = volumes(*g, **incremental);
        ASSERT_OK(a);
        auto b = volumes(*g, **fresh);
        ASSERT_OK(b);
        ASSERT_EQ(a->bytes.size(), b->bytes.size());
        const Comparison cmp = compare(*a, *b);
        EXPECT_GT(cmp.solid, 1000U) << "the scene fills the volume";
        EXPECT_GT(b->emissive, 0U) << "the glowing cube is voxelised";
        EXPECT_EQ(cmp.differ, 0U) << "texels differing from a fresh voxelisation after step " << i;
        camera += glm::vec3(step(rng), 0.5F * step(rng), step(rng));
    }
    EXPECT_GE(scrolls, 8) << "the walk scrolls the finest level";
    EXPECT_TRUE(streamed_on_a_scroll) << "a tile streamed in on a step that scrolled";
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
    EXPECT_EQ(a->bytes, b->bytes);
}

// #491 review: the app gathers InstancedMesh placements culled to the
// coarsest volume, grown (voxel_gather_cull), so the gathered list changes
// as the volume scrolls. A walk through a field of scattered placements,
// gathered as frame_gi gathers them, rebuilds on every level exactly the
// slabs that entered: the placements that come and go change no voxel the
// last voxelisation kept. (When the batch was one record, every coarsest
// scroll rebuilt every level whole.)
TEST(GpuGiVoxelScroll, PlacementsGatheredAtTheVolumesEdgeDirtyNothing) {
    QUAT_REQUIRE_GPU(g);
    namespace a = engine::asset;
    namespace sc = engine::scene;
    a::AssetManager assets;
    // Real meshes (the voxeliser draws them): a 1.2 m cube.
    const auto mesh = assets.load<a::MeshAsset>("test/rock", [&g](const std::filesystem::path&) {
        return occ::upload_box(*g, glm::vec3(-0.6F), glm::vec3(0.6F));
    });
    const auto material = assets.load<a::MaterialAsset>("test/stone", [&g](const std::filesystem::path&) {
        return upload_color(*g, glm::vec3(0.6F, 0.5F, 0.4F));
    });
    ASSERT_TRUE(mesh.is_loaded() && material.is_loaded());
    // Rocks every 7 m (jittered, rotated, scaled) over 420 m square.
    entt::registry registry;
    const entt::entity field = registry.create();
    registry.emplace<sc::Transform>(field).world = glm::mat4(1.0F);
    auto& placements = registry.emplace<sc::InstancedMesh>(field);
    std::mt19937 rng(491);
    std::uniform_real_distribution<float> jitter(-2.5F, 2.5F);
    for (int z = -30; z <= 30; ++z) {
        for (int x = -30; x <= 30; ++x) {
            sc::InstanceTransform t;
            t.position = {7.0F * static_cast<float>(x) + jitter(rng), 0.3F * jitter(rng),
                          7.0F * static_cast<float>(z) + jitter(rng)};
            t.rotation = glm::angleAxis(jitter(rng), glm::vec3(0.0F, 1.0F, 0.0F));
            t.scale = glm::vec3(1.0F + 0.2F * jitter(rng));
            placements.instances.push_back(t);
        }
    }
    sc::InstancedMeshParts parts;
    parts.parts.push_back(sc::InstancedMeshPart{mesh, material, glm::mat4(1.0F)});
    parts.bounds = sc::instanced_parts_bounds(parts.parts);
    parts.resolved = sc::instanced_mesh_source_hash(placements);
    registry.emplace<sc::InstancedMeshParts>(field, std::move(parts));

    r::GiSettings s;
    s.enabled = true;
    s.probes_xz = 8;
    s.probes_y = 4;
    s.probe_spacing_m = 1.5F;
    s.cascades = 3;
    auto tracer = make_tracer(*g);
    ASSERT_OK(tracer);
    std::optional<r::ProbeCascade> previous;
    std::size_t first_count = 0;
    bool list_changed = false;
    int coarse_scrolls = 0;
    for (int step = 0; step < 24; ++step) {
        const glm::vec3 camera{1.9F * static_cast<float>(step), 1.7F, -0.8F * static_cast<float>(step)};
        const r::ProbeCascade cascade =
            r::probe_cascade_around(s, camera, previous ? &*previous : nullptr);
        const int coarsest = cascade.count - 1;
        const r::VoxelVolume gather =
            r::voxel_volume_for(cascade.levels[static_cast<std::size_t>(coarsest)]);
        r::InstancedDrawList draws;
        (void)sc::append_instanced_draws(registry, r::voxel_gather_cull(gather),
                                         sc::InstancedPass::opaque, draws);
        ASSERT_FALSE(draws.instances.empty());
        if (step == 0) first_count = draws.instances.size();
        list_changed = list_changed || draws.instances.size() != first_count;
        ASSERT_OK(prepare(*g, **tracer, cascade, draws));
        if (previous) {
            for (int l = 0; l < cascade.count; ++l) {
                const auto i = static_cast<std::size_t>(l);
                const r::VoxelVolume before = r::voxel_volume_for(previous->levels[i]);
                const r::VoxelVolume now = r::voxel_volume_for(cascade.levels[i]);
                const std::vector<r::VoxelRegion> slabs = r::scroll_slabs(before, now);
                const std::span<const r::VoxelRegion> rebuilt = (*tracer)->last_regions(l);
                ASSERT_EQ(rebuilt.size(), slabs.size()) << "step " << step << " level " << l;
                for (std::size_t k = 0; k < slabs.size(); ++k) {
                    EXPECT_EQ(rebuilt[k].lo, slabs[k].lo) << "step " << step << " level " << l;
                    EXPECT_EQ(rebuilt[k].hi, slabs[k].hi) << "step " << step << " level " << l;
                }
                if (l == coarsest && before.base != now.base) ++coarse_scrolls;
            }
        }
        // Every fourth step, the kept volumes equal a fresh voxelisation of
        // the gathered placements (#491 re-review).
        if (step % 4 == 3) {
            auto fresh = make_tracer(*g);
            ASSERT_OK(fresh);
            ASSERT_OK(prepare(*g, **fresh, cascade, draws));
            auto kept = volumes(*g, **tracer);
            ASSERT_OK(kept);
            auto from_scratch = volumes(*g, **fresh);
            ASSERT_OK(from_scratch);
            const Comparison cmp = compare(*kept, *from_scratch);
            EXPECT_GT(cmp.solid, 100U) << "the placements fill the volumes";
            EXPECT_EQ(cmp.differ, 0U) << "texels differing from a fresh voxelisation, step " << step;
        }
        previous = cascade;
    }
    // The walk does what the test is for.
    EXPECT_GE(coarse_scrolls, 3);
    EXPECT_TRUE(list_changed) << "placements entered and left the gathered list";
}

// #501 (from the #491 review): the voxeliser culls an instance of a batch
// against the clip boxes by its bounds with one voxel of margin
// (instance_in_clips). Closed meshes need less, since the boundary nudge
// moves their faces inward; a single-sided quad lying exactly on a voxel
// plane is nudged against its normal, out of the instance's own bounds and
// into the voxel row below. Here the quad stands on the plane the volume's
// bottom face is on; a scroll one spacing down brings the row below it in as
// the top row of a new slab, whose clip box the instance's bounds reach only
// through the margin. With a margin of 0 the quad is culled there and the
// kept volumes differ from a fresh voxelisation.
TEST(GpuGiVoxelScroll, AnOpenQuadOnAVoxelPlaneIsVoxelisedInTheSlabBelowIt) {
    QUAT_REQUIRE_GPU(g);
    std::vector<asset::Vertex> verts(4);
    const std::array<glm::vec3, 4> corners{{{0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F},
                                            {1.0F, 0.0F, 1.0F}, {1.0F, 0.0F, 0.0F}}};
    for (std::size_t i = 0; i < 4; ++i) {
        verts[i].position = corners[i];
        verts[i].normal = {0.0F, 1.0F, 0.0F};
        verts[i].uv = {corners[i].x, corners[i].z};
        verts[i].tangent = {1.0F, 0.0F, 0.0F, 1.0F};
    }
    auto quad = quat::test::upload_mesh(*g, verts, std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3});
    ASSERT_OK(quad);
    auto stone = upload_color(*g, glm::vec3(0.7F));
    ASSERT_OK(stone);
    r::GiSettings s = test_gi();
    s.cascades = 1;
    const glm::vec3 camera{0.0F, 2.0F, 0.0F};
    const r::ProbeCascade first = r::probe_cascade_around(s, camera, nullptr);
    // The plane the first volume's bottom face is on (an exact multiple of
    // the voxel size, which is a power of two here).
    const float plane = r::voxel_volume_for(first.finest()).min_corner().y;
    std::vector<r::DrawItem> items;
    for (const float x : {-6.0F, -2.0F, 2.0F}) {
        items.push_back({&*quad, &*stone,
                         glm::scale(glm::translate(glm::mat4(1.0F), glm::vec3(x, plane, -2.0F)),
                                    glm::vec3(3.0F, 1.0F, 3.0F))});
    }
    const r::InstancedDrawList draws = r::batch_draws(items);
    ASSERT_EQ(draws.draws.size(), 1U) << "one batch: its instances are culled";
    auto tracer = make_tracer(*g);
    ASSERT_OK(tracer);
    ASSERT_OK(prepare(*g, **tracer, first, draws));
    const glm::ivec3 base_before = (*tracer)->volume().base;
    // Down past 0.75 of a probe spacing: the volume scrolls one spacing.
    const r::ProbeCascade second =
        r::probe_cascade_around(s, camera - glm::vec3(0.0F, 1.6F, 0.0F), &first);
    ASSERT_OK(prepare(*g, **tracer, second, draws));
    ASSERT_LT((*tracer)->volume().base.y, base_before.y) << "the volume scrolled down";
    ASSERT_FALSE((*tracer)->last_regions().empty());
    auto fresh = make_tracer(*g);
    ASSERT_OK(fresh);
    ASSERT_OK(prepare(*g, **fresh, second, draws));
    auto kept = volumes(*g, **tracer);
    ASSERT_OK(kept);
    auto from_scratch = volumes(*g, **fresh);
    ASSERT_OK(from_scratch);
    const Comparison cmp = compare(*kept, *from_scratch);
    // The quads' voxels: three 3 x 3 m quads of 0.5 m voxels, in the row
    // below the plane (which only the new slab holds).
    EXPECT_GE(cmp.solid, 50U) << "the quads are voxelised from scratch";
    EXPECT_EQ(cmp.differ, 0U) << "the scroll's slab holds the quads' voxels";
}

} // namespace
