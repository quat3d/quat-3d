// Clustered decals on forward-shaded surfaces (R24.2): a blended and a glass
// table top under a decal box, drawn by the real TransparentPass with the
// decals DecalPass binned into the LightCullPass's clusters. The textured
// cases, held to the CPU reference, are in transparent_decal_apply_test.cpp.

#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "render/transparent_decal_rig.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace quat::test::transparent_scene;

// A decal projecting straight down onto the table top around (x, z).
[[nodiscard]] r::DecalGpu decal_at(float x, float z, glm::vec3 colour, float size = 2.0F) {
    r::DecalLook look;
    look.color = {colour, 1.0F};
    look.channels = r::decal_channel_albedo;
    look.edge_fade = 0.0F;
    auto d = r::make_decal_gpu(box({x, k_top, z}, {size, 0.6F, size}), look);
    EXPECT_TRUE(d.has_value());
    return d.value_or(r::DecalGpu{});
}

} // namespace

TEST(GpuTransparentDecals, PaintBlendedSurfacesOnlyInsideTheirBox) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    ASSERT_TRUE(rig->pass->applies_decals()) << "lavapipe and CI GPUs index non-uniformly";
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    auto plain = draw(*g, *rig, *mat, {});
    ASSERT_OK(plain);
    const r::DecalGpu red = decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F});
    auto painted = draw(*g, *rig, *mat, std::span(&red, 1));
    ASSERT_OK(painted);

    const glm::uvec2 in = pixel_of({-1.0F, k_top, 0.0F});
    const glm::uvec2 out = pixel_of({1.8F, k_top, 0.0F});
    const glm::vec3 before = rgb(*plain, in);
    const glm::vec3 after = rgb(*painted, in);
    // Blue glaze over green before; an opaque red decal: red, and no green
    // shows through any more (the decal covers the surface).
    EXPECT_GT(before.g, before.r);
    EXPECT_GT(after.r, 4.0F * after.g) << "r " << after.r << " g " << after.g;
    EXPECT_LT(after.g, 0.25F * before.g);
    // Off the decal the surface is bit for bit as drawn without decals.
    EXPECT_TRUE(same_pixel(*plain, *painted, out.x, out.y));
}

TEST(GpuTransparentDecals, StackInDrawOrder) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const std::vector<r::DecalGpu> red_then_blue{decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F}),
                                                 decal_at(-1.0F, 0.0F, {0.0F, 0.0F, 1.0F}, 1.0F)};
    auto img = draw(*g, *rig, *mat, red_then_blue);
    ASSERT_OK(img);
    const glm::vec3 centre = rgb(*img, pixel_of({-1.0F, k_top, 0.0F}));
    const glm::vec3 ring = rgb(*img, pixel_of({-1.0F, k_top, 0.8F}));
    EXPECT_GT(centre.b, 4.0F * centre.r) << "the later decal draws on top";
    EXPECT_GT(ring.r, 4.0F * ring.b) << "outside the smaller blue box the red one shows";
}

TEST(GpuTransparentDecals, CoverGlassSoItStopsTransmitting) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto glass = material(*g, true);
    ASSERT_OK(glass);
    auto clear = draw(*g, *rig, *glass, {});
    ASSERT_OK(clear);
    const r::DecalGpu red = decal_at(-1.0F, 0.0F, {1.0F, 0.0F, 0.0F});
    auto stickered = draw(*g, *rig, *glass, std::span(&red, 1));
    ASSERT_OK(stickered);

    const glm::uvec2 in = pixel_of({-1.0F, k_top, 0.0F});
    const glm::uvec2 out = pixel_of({1.8F, k_top, 0.0F});
    const glm::vec3 before = rgb(*clear, in);
    const glm::vec3 after = rgb(*stickered, in);
    EXPECT_GT(before.g, 0.5F) << "clear glass shows the green behind it";
    EXPECT_LT(after.g, 0.25F * before.g) << "the sticker blocks the transmitted light";
    EXPECT_GT(after.r, 4.0F * after.g);
    EXPECT_TRUE(same_pixel(*clear, *stickered, out.x, out.y));
}

// One pass over several frames: its decal set is one descriptor buffer
// rewritten in place every frame (the pass belongs to one frame-in-flight
// slot). Each frame shows its own decals, none included: nothing is left
// over from the frame before.
TEST(GpuTransparentDecals, OnePassRewritesItsDecalSetEveryFrame) {
    QUAT_REQUIRE_GPU(g);
    auto rig = make_rig(*g);
    ASSERT_OK(rig);
    auto mat = material(*g, false);
    ASSERT_OK(mat);
    const glm::uvec2 left = pixel_of({-1.5F, k_top, 0.0F});
    const glm::uvec2 right = pixel_of({1.5F, k_top, 0.0F});

    const r::DecalGpu red = decal_at(-1.5F, 0.0F, {1.0F, 0.0F, 0.0F}, 1.0F);
    auto first = draw(*g, *rig, *mat, std::span(&red, 1));
    ASSERT_OK(first);
    auto plain = draw(*g, *rig, *mat, {});
    ASSERT_OK(plain);
    const r::DecalGpu blue = decal_at(1.5F, 0.0F, {0.0F, 0.0F, 1.0F}, 1.0F);
    auto third = draw(*g, *rig, *mat, std::span(&blue, 1));
    ASSERT_OK(third);

    const glm::vec3 red_px = rgb(*first, left);
    EXPECT_GT(red_px.r, 4.0F * red_px.g) << "frame 1: the red decal";
    EXPECT_TRUE(same_pixel(*first, *plain, right.x, right.y));
    EXPECT_TRUE(same_pixel(*third, *plain, left.x, left.y)) << "frame 3: no red left over";
    const glm::vec3 blue_px = rgb(*third, right);
    const glm::vec3 plain_px = rgb(*plain, right);
    EXPECT_GT(blue_px.b, plain_px.b) << "frame 3: the blue decal";
    EXPECT_LT(blue_px.g, 0.25F * plain_px.g);
}
