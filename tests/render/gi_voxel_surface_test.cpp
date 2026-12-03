// R15.1 / #413: where the tier-0 tracer's voxel scene puts a surface inside
// a voxel. A voxel whose surfaces face several ways (both faces of a thin
// slab, the edge of a box) holds the bounding box of the geometry in it
// (lib/gi_voxels.slang, VoxelBox), so a 0.1 m floor slab is not 0.5 m thick
// and a pillar's top edge is not lifted to the next voxel boundary, where
// gi-room's stood in the skylight's sunbeam. Before #413 such voxels were
// solid throughout. Shared fixtures: gi_fixtures.hpp.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/voxel_regions.hpp"
#include "render/gi_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/volume_readback.hpp"

namespace {

using namespace quat::test::gi;

// Mirrors lib/gi_voxels.slang: VOXEL_BOX_SLICES, VOXEL_HOLDS_BOX / _PLANE
// (GiVoxelSurfaceConstants checks them against the shader source).
constexpr int k_slices = 16;
constexpr int k_holds_box = 128;
constexpr int k_holds_plane = 255;

std::string gi_voxels_source() {
    std::ifstream f(std::string(QUAT_SHADER_SOURCE_DIR) + "/lib/gi_voxels.slang");
    return {(std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()};
}

TEST(GiVoxelSurfaceConstants, MirrorTheShader) {
    const std::string text = gi_voxels_source();
    std::smatch m;
    ASSERT_TRUE(std::regex_search(text, m, std::regex(R"(static const int VOXEL_BOX_SLICES\s*=\s*([0-9]+)\s*;)")));
    EXPECT_EQ(std::stoi(m[1].str()), k_slices);
    ASSERT_TRUE(std::regex_search(
        text, m, std::regex(R"(static const float VOXEL_HOLDS_BOX\s*=\s*([0-9.]+)\s*/\s*255\.0\s*;)")));
    EXPECT_EQ(std::lround(std::stof(m[1].str())), k_holds_box);
    ASSERT_TRUE(std::regex_search(text, m, std::regex(R"(static const float VOXEL_HOLDS_PLANE\s*=\s*([0-9.]+)\s*;)")));
    EXPECT_EQ(std::lround(std::stof(m[1].str()) * 255.0F), k_holds_plane);
}

// What the resolved voxel scene holds at a world point (finest level).
struct VoxelSurface {
    bool      solid = false;
    bool      box = false;   // a surface box (else a plane point)
    glm::vec3 lo{0.0F};      // box: its world bounds; plane: the surface point
    glm::vec3 hi{0.0F};
};

struct VoxelSurfaces {
    std::vector<std::byte> albedo;
    std::vector<std::byte> positions;
    r::VoxelVolume         volume;

    [[nodiscard]] VoxelSurface at(const glm::vec3& world) const {
        const glm::ivec3 p(glm::floor((world - volume.min_corner()) / volume.voxel_size));
        VoxelSurface s;
        if (glm::any(glm::lessThan(p, glm::ivec3(0))) ||
            glm::any(glm::greaterThanEqual(p, volume.dims))) {
            return s;
        }
        // The images are toroidal (voxel_regions.hpp): the voxel's texel.
        const glm::ivec3 t3 = r::voxel_storage(volume, p);
        const std::size_t i =
            ((static_cast<std::size_t>(t3.z) * static_cast<std::size_t>(volume.dims.y) +
              static_cast<std::size_t>(t3.y)) * static_cast<std::size_t>(volume.dims.x) +
             static_cast<std::size_t>(t3.x)) * 4;
        s.solid = std::to_integer<int>(albedo[i + 3]) > 127;
        if (!s.solid) return s;
        const glm::ivec4 t(std::to_integer<int>(positions[i]), std::to_integer<int>(positions[i + 1]),
                           std::to_integer<int>(positions[i + 2]),
                           std::to_integer<int>(positions[i + 3]));
        const glm::vec3 corner = volume.min_corner() + glm::vec3(p) * volume.voxel_size;
        s.box = t.a == k_holds_box;
        if (s.box) {
            const glm::ivec3 b(t);
            s.lo = corner + glm::vec3(b & 15) / static_cast<float>(k_slices) * volume.voxel_size;
            s.hi = corner + glm::vec3((b >> 4) + 1) / static_cast<float>(k_slices) * volume.voxel_size;
        } else {
            EXPECT_EQ(t.a, k_holds_plane);
            s.lo = s.hi = corner + glm::vec3(t) / 255.0F * volume.voxel_size;
        }
        return s;
    }
};

// gi-room's floor slab and pillar on the ground, voxelised with the
// default settings (0.5 m voxels).
std::expected<VoxelSurfaces, Error> voxelise_slab_and_pillar(quat::test::GpuContext& g) {
    const occ::Camera cam = occ::look_at({0.0F, 1.7F, 3.2F}, {0.0F, 1.3F, -4.0F}, 78.0F);
    auto scene = make_scene(g,
                            {{{-30.0F, -1.0F, -30.0F}, {30.0F, 0.0F, 30.0F}, 0},   // ground
                             {{-5.3F, 0.0F, -4.3F}, {5.3F, 0.1F, 4.3F}, 0},       // floor slab
                             {{-2.7F, 0.0F, -2.3F}, {-1.7F, 2.2F, -1.3F}, 0}},    // pillar
                            {glm::vec3(0.7F)}, cam);
    if (!scene) return std::unexpected(scene.error());
    auto passes = make_passes(g);
    if (!passes) return std::unexpected(passes.error());
    r::GiSettings gi;
    gi.enabled = true;
    r::DirectionalLightParams sun;
    sun.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    sun.color = {1.0F, 1.0F, 1.0F, 3.0F};
    if (auto f = render(g, *passes, *scene, sun, gi, 1); !f) return std::unexpected(f.error());
    const rhi::GpuImage* albedo = passes->tracer->albedo_volume();
    const rhi::GpuImage* positions = passes->tracer->position_volume();
    if (albedo == nullptr || positions == nullptr) return std::unexpected(Error{"no voxel volumes"});
    VoxelSurfaces out;
    out.volume = passes->tracer->volume(0);
    int levels = 1;
    while (levels < r::k_max_cascades && passes->tracer->volume(levels).voxel_count() > 0) {
        ++levels;
    }
    const VkExtent3D extent{static_cast<std::uint32_t>(out.volume.dims.x),
                            static_cast<std::uint32_t>(out.volume.dims.y),
                            static_cast<std::uint32_t>(out.volume.dims.z * levels)};
    auto a = quat::test::read_image_bytes(g, albedo->handle(), extent, 4);
    if (!a) return std::unexpected(a.error());
    auto q = quat::test::read_image_bytes(g, positions->handle(), extent, 4);
    if (!q) return std::unexpected(q.error());
    out.albedo = std::move(*a);
    out.positions = std::move(*q);
    return out;
}

std::string describe(const VoxelSurface& s) {
    if (!s.solid) return "empty";
    return std::format("{} ({:.3f} {:.3f} {:.3f}) .. ({:.3f} {:.3f} {:.3f})", s.box ? "box" : "plane",
                       s.lo.x, s.lo.y, s.lo.z, s.hi.x, s.hi.y, s.hi.z);
}

// A 0.1 m slab in 0.5 m voxels holds both its faces in one voxel. Its
// surface box is the slab: at most one slice (1/16 voxel) thicker, and as
// wide as the voxel. Before #413 the voxel was solid to its top, 0.4 m
// above the floor.
TEST(GpuGiVoxelSurfaces, AThinSlabIsAsThickAsItIs) {
    QUAT_REQUIRE_GPU(g);
    auto v = voxelise_slab_and_pillar(*g);
    ASSERT_OK(v);
    const float vs = v->volume.voxel_size;
    ASSERT_GT(vs, 0.3F) << "the slab must be thinner than a voxel for this test";
    const float slice = vs / static_cast<float>(k_slices);
    for (const glm::vec3 p : {glm::vec3(0.3F, 0.05F, 0.8F), glm::vec3(3.3F, 0.05F, -2.2F),
                              glm::vec3(-4.2F, 0.05F, 2.7F)}) {
        const VoxelSurface s = v->at(p);
        const std::string what = describe(s);
        ASSERT_TRUE(s.solid) << what;
        ASSERT_TRUE(s.box) << what;
        EXPECT_LE(s.lo.y, 0.0F + 1e-4F) << what;
        EXPECT_GE(s.hi.y, 0.1F - 1e-4F) << what;
        EXPECT_LE(s.hi.y, 0.1F + slice + 1e-4F) << what;
        EXPECT_NEAR(s.hi.x - s.lo.x, vs, 1e-4F) << what;
        EXPECT_NEAR(s.hi.z - s.lo.z, vs, 1e-4F) << what;
    }
}

// The pillar's top (2.2 m) lies inside the voxels 2.0 .. 2.5 m. Along its
// edges those voxels also hold its sides: their boxes end at the pillar's
// height and at its sides (within a slice), not at the voxel's. The voxel
// over its middle holds only the top face: a plane at its height.
TEST(GpuGiVoxelSurfaces, ABoxEdgeStandsAtTheBoxesHeight) {
    QUAT_REQUIRE_GPU(g);
    auto v = voxelise_slab_and_pillar(*g);
    ASSERT_OK(v);
    const float vs = v->volume.voxel_size;
    ASSERT_NEAR(vs, 0.5F, 1e-4F) << "the points below are placed for 0.5 m voxels";
    const float slice = vs / static_cast<float>(k_slices);
    // The -x edge (x = -2.7 in the voxel -3.0 .. -2.5), mid-way along z.
    {
        const VoxelSurface s = v->at({-2.6F, 2.1F, -1.8F});
        const std::string what = describe(s);
        ASSERT_TRUE(s.solid) << what;
        ASSERT_TRUE(s.box) << what;
        EXPECT_GE(s.hi.y, 2.2F - 1e-4F) << what;
        EXPECT_LE(s.hi.y, 2.2F + slice + 1e-4F) << what;
        EXPECT_LE(s.lo.x, -2.7F + 1e-4F) << what;
        EXPECT_GE(s.lo.x, -2.7F - slice - 1e-4F) << what;
    }
    // The +x, +z corner (x = -1.7 in -2.0 .. -1.5, z = -1.3 in -1.5 .. -1.0).
    {
        const VoxelSurface s = v->at({-1.8F, 2.1F, -1.4F});
        const std::string what = describe(s);
        ASSERT_TRUE(s.solid) << what;
        ASSERT_TRUE(s.box) << what;
        EXPECT_LE(s.hi.y, 2.2F + slice + 1e-4F) << what;
        EXPECT_GE(s.hi.x, -1.7F - 1e-4F) << what;
        EXPECT_LE(s.hi.x, -1.7F + slice + 1e-4F) << what;
        EXPECT_GE(s.hi.z, -1.3F - 1e-4F) << what;
        EXPECT_LE(s.hi.z, -1.3F + slice + 1e-4F) << what;
    }
    // The middle of the top face: one plane, at the pillar's height.
    {
        const VoxelSurface s = v->at({-2.25F, 2.1F, -1.75F});
        const std::string what = describe(s);
        ASSERT_TRUE(s.solid) << what;
        ASSERT_FALSE(s.box) << what;
        EXPECT_NEAR(s.lo.y, 2.2F, vs / 255.0F + 2e-3F * vs) << what;
    }
    // Nothing above the pillar.
    EXPECT_FALSE(v->at({-2.2F, 2.7F, -1.8F}).solid);
}

} // namespace
