// Parallax occlusion mapping, CPU reference (R28, engine/renderer/parallax.hpp):
// the texture-space frame from derivatives, the march against fields whose
// answer is known in closed form, the step policy, the LOD fade and the soft
// self-shadow. The GPU march is checked against this reference in
// parallax_gpu_test.cpp.

#include <cmath>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "engine/renderer/parallax.hpp"

namespace {

namespace r = engine::renderer;

// The plane z = 0 textured with uv = xy / 2 (one uv unit = 2 m), seen
// through arbitrary (non-axis-aligned) pixel derivatives.
r::ParallaxFrame plane_frame() {
    const glm::vec3 dpdx(0.010F, 0.003F, 0.0F);
    const glm::vec3 dpdy(-0.002F, 0.012F, 0.0F);
    return r::parallax_frame(dpdx, dpdy, glm::vec2(dpdx) * 0.5F, glm::vec2(dpdy) * 0.5F,
                             glm::vec3(0.0F, 0.0F, 1.0F));
}

r::ParallaxParams params(float scale, float reference = 0.0F) {
    r::ParallaxParams p;
    p.uv = {0.3F, 0.7F};
    p.scale = scale;
    p.reference = reference;
    p.texels_per_uv = 1024.0F;
    p.lod = 0.0F;
    return p;
}

TEST(Parallax, FrameRecoversTheUvGradientsAndScale) {
    const r::ParallaxFrame f = plane_frame();
    ASSERT_TRUE(f.valid);
    EXPECT_NEAR(f.grad_u.x, 0.5F, 1e-5F);
    EXPECT_NEAR(f.grad_u.y, 0.0F, 1e-5F);
    EXPECT_NEAR(f.grad_v.x, 0.0F, 1e-5F);
    EXPECT_NEAR(f.grad_v.y, 0.5F, 1e-5F);
    EXPECT_NEAR(f.world_per_uv, 2.0F, 1e-4F);
    // Constant uv (no texture gradient) and edge-on pixels are degenerate.
    EXPECT_FALSE(r::parallax_frame({0.01F, 0, 0}, {0, 0.01F, 0}, {}, {}, {0, 0, 1}).valid);
    EXPECT_FALSE(r::parallax_frame({0.01F, 0, 0}, {0.02F, 0, 0}, {1, 0}, {0, 1}, {0, 0, 1}).valid);
}

// A constant height h: the ray stops at depth 1 - h, exactly (the secant
// step is exact on a plane), at the offset the geometry predicts.
TEST(Parallax, MarchHitsAConstantHeightExactly) {
    const r::ParallaxFrame f = plane_frame();
    const float h = 0.6F;
    const r::HeightField field = [h](glm::vec2) { return h; };
    const glm::vec3 to_eye = glm::normalize(glm::vec3(1.0F, 0.0F, 1.0F)); // 45 degrees
    const r::ParallaxParams p = params(0.02F);
    const r::ParallaxHit hit = r::parallax_march(field, f, to_eye, p);
    EXPECT_NEAR(hit.depth, 0.4F, 1e-5F);
    // 0.4 of 0.02 uv x 2 m = 1.6 cm deep, along a 45-degree ray.
    const float depth_m = 0.4F * 0.02F * 2.0F;
    EXPECT_NEAR(hit.travel, depth_m * std::sqrt(2.0F), 1e-6F);
    // Seen from +x the hit moves toward -x: depth x tan(45) in metres, / 2 m per uv.
    EXPECT_NEAR(hit.uv.x, p.uv.x - depth_m / 2.0F, 1e-6F);
    EXPECT_NEAR(hit.uv.y, p.uv.y, 1e-6F);
}

TEST(Parallax, TopAndOffSurfacesAreFlat) {
    const r::ParallaxFrame f = plane_frame();
    const r::HeightField top = [](glm::vec2) { return 1.0F; };
    const glm::vec3 eye = glm::normalize(glm::vec3(0.3F, -0.5F, 1.0F));
    r::ParallaxHit hit = r::parallax_march(top, f, eye, params(0.05F));
    EXPECT_EQ(hit.depth, 0.0F);
    EXPECT_EQ(hit.travel, 0.0F);
    EXPECT_EQ(hit.uv, params(0.05F).uv);
    // Scale 0, a back-facing view, and a degenerate frame: no relief at all.
    for (const r::ParallaxHit& h :
         {r::parallax_march(top, f, eye, params(0.0F)),
          r::parallax_march(top, f, -eye, params(0.05F)),
          r::parallax_march(top, r::ParallaxFrame{}, eye, params(0.05F))}) {
        EXPECT_EQ(h.scale, 0.0F);
        EXPECT_EQ(h.travel, 0.0F);
        EXPECT_EQ(h.uv, params(0.05F).uv);
    }
}

// Reference plane 0.5: the map's middle lies on the polygon. A surface at
// the top (above the polygon) is hit where the ray enters, with no depth
// offset (conservative depth); one at the bottom, 0.5 of the depth below.
TEST(Parallax, ReferencePlaneShiftsTheEntry) {
    const r::ParallaxFrame f = plane_frame();
    const glm::vec3 eye = glm::normalize(glm::vec3(1.0F, 0.0F, 1.0F));
    const r::ParallaxParams p = params(0.02F, 0.5F);
    const float full_m = 0.02F * 2.0F;
    const r::ParallaxHit high = r::parallax_march([](glm::vec2) { return 1.0F; }, f, eye, p);
    EXPECT_EQ(high.travel, 0.0F);
    EXPECT_NEAR(high.uv.x, p.uv.x + 0.5F * full_m / 2.0F, 1e-6F); // entry, toward the eye
    const r::ParallaxHit low = r::parallax_march([](glm::vec2) { return 0.0F; }, f, eye, p);
    EXPECT_NEAR(low.depth, 1.0F, 1e-6F);
    EXPECT_NEAR(low.travel, 0.5F * full_m * std::sqrt(2.0F), 1e-6F);
    EXPECT_NEAR(low.uv.x, p.uv.x - 0.5F * full_m / 2.0F, 1e-6F);
}

// A step: the ray must stop on the near wall of a raised block, not pass
// through it (the linear search's job).
TEST(Parallax, MarchStopsAtAnOccludingStep) {
    const r::ParallaxFrame f = plane_frame();
    // Low (0) for u < 0.31, high (1) beyond; the pixel is at u = 0.3, on the
    // low side, 0.01 uv from the step.
    const r::HeightField step = [](glm::vec2 uv) { return uv.x < 0.31F ? 0.0F : 1.0F; };
    const glm::vec3 eye = glm::normalize(glm::vec3(1.0F, 0.0F, 1.0F));
    // Seen from +x the ray heads away from the block (toward -x) and lands on
    // the floor.
    const r::ParallaxHit floor = r::parallax_march(step, f, eye, params(0.02F));
    EXPECT_NEAR(floor.depth, 1.0F, 1e-6F);
    EXPECT_LT(floor.uv.x, 0.3F);
    // Seen from -x it heads into the block: 0.02 uv per full depth at 45
    // degrees reaches u = 0.31 at depth 0.5, where it stops on the block's
    // wall instead of reaching the floor at depth 1.
    const r::ParallaxHit wall =
        r::parallax_march(step, f, glm::vec3(-eye.x, 0.0F, eye.z), params(0.02F));
    EXPECT_NEAR(wall.depth, 0.5F, 1.0F / r::parallax_min_steps);
    EXPECT_NEAR(wall.uv.x, 0.31F, 0.02F / r::parallax_min_steps);
    // From u = 0.32, on the block, the ray hits its top at once.
    r::ParallaxParams on_top = params(0.02F);
    on_top.uv.x = 0.32F;
    EXPECT_EQ(r::parallax_march(step, f, eye, on_top).depth, 0.0F);
}

TEST(Parallax, StepCountFollowsAngleAndFootprint) {
    // Head-on: the minimum; grazing: up to the maximum, but never more than
    // the texels crossed at the mip sampled.
    EXPECT_EQ(r::parallax_step_count({0.0F, 0.0F}, 1.0F, 1024.0F, 0.0F), r::parallax_min_steps);
    EXPECT_EQ(r::parallax_step_count({1.0F, 0.0F}, 0.0F, 1024.0F, 0.0F), r::parallax_max_steps);
    EXPECT_EQ(r::parallax_step_count({0.012F, 0.0F}, 0.0F, 1024.0F, 0.0F), 13.0F); // 12.3 texels
    EXPECT_EQ(r::parallax_step_count({0.012F, 0.0F}, 0.0F, 1024.0F, 1.0F), r::parallax_min_steps);
    EXPECT_EQ(r::parallax_step_count({1.0F, 0.0F}, 0.5F, 1024.0F, 0.0F), 20.0F);
}

TEST(Parallax, ReliefFadesWithTheMipLevel) {
    EXPECT_EQ(r::parallax_lod_fade(0.0F), 1.0F);
    EXPECT_EQ(r::parallax_lod_fade(r::parallax_fade_lod_start), 1.0F);
    EXPECT_NEAR(r::parallax_lod_fade(0.5F * (r::parallax_fade_lod_start + r::parallax_fade_lod_end)),
                0.5F, 1e-6F);
    EXPECT_EQ(r::parallax_lod_fade(r::parallax_fade_lod_end), 0.0F);
    const r::ParallaxFrame f = plane_frame();
    const r::HeightField low = [](glm::vec2) { return 0.0F; };
    const glm::vec3 eye(0.0F, 0.0F, 1.0F);
    r::ParallaxParams p = params(0.02F);
    p.lod = 10.0F;
    EXPECT_EQ(r::parallax_march(low, f, eye, p).travel, 0.0F); // faded out
    p.fade_with_lod = false; // the shadow casters keep the relief
    EXPECT_NEAR(r::parallax_march(low, f, eye, p).travel, 0.04F, 1e-6F);
}

// Soft self-shadow: a point in a trench beside a wall is shadowed when the
// light comes over the wall, lit when it comes from the open side.
TEST(Parallax, SelfShadowFallsFromTheWallSide) {
    const r::ParallaxFrame f = plane_frame();
    const r::HeightField trench = [](glm::vec2 uv) { return uv.x < 0.31F ? 0.0F : 1.0F; };
    const r::ParallaxParams p = params(0.02F);
    const r::ParallaxHit hit = r::parallax_march(trench, f, glm::vec3(0.0F, 0.0F, 1.0F), p);
    ASSERT_NEAR(hit.depth, 1.0F, 1e-6F);
    const glm::vec3 over_wall = glm::normalize(glm::vec3(1.0F, 0.0F, 0.5F));
    const glm::vec3 open_side = glm::normalize(glm::vec3(-1.0F, 0.0F, 0.5F));
    EXPECT_LT(r::parallax_self_shadow(trench, f, hit, over_wall, p), 0.05F);
    EXPECT_EQ(r::parallax_self_shadow(trench, f, hit, open_side, p), 1.0F);
    // Light from below the horizon or a hit on the top: nothing to compute.
    EXPECT_EQ(r::parallax_self_shadow(trench, f, hit, glm::vec3(1.0F, 0.0F, -0.1F), p), 1.0F);
}

// The shadow ray takes m - 1 height samples: the m-th would sit on the top
// plane with weight 0 (#459).
TEST(Parallax, SelfShadowSkipsTheZeroWeightSample) {
    const r::ParallaxFrame f = plane_frame();
    const r::HeightField trench = [](glm::vec2 uv) { return uv.x < 0.31F ? 0.0F : 1.0F; };
    const r::ParallaxParams p = params(0.02F);
    const r::ParallaxHit hit = r::parallax_march(trench, f, glm::vec3(0.0F, 0.0F, 1.0F), p);
    ASSERT_GT(hit.depth, 0.0F);
    int samples = 0;
    const r::HeightField counted = [&](glm::vec2 uv) {
        ++samples;
        return trench(uv);
    };
    // Head-on light: no shift, so the step count is the minimum.
    const float shadow =
        r::parallax_self_shadow(counted, f, hit, glm::vec3(0.0F, 0.0F, 1.0F), p);
    EXPECT_EQ(samples, static_cast<int>(r::parallax_min_shadow_steps) - 1);
    EXPECT_EQ(shadow, 1.0F);
}

} // namespace
