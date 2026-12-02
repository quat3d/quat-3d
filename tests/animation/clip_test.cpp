// Animation clip sampling: LINEAR / STEP / slerp, clamping, malformed samplers.

#include <vector>

#include <gtest/gtest.h>

#include "engine/animation/clip.hpp"
#include "support/glm_near.hpp"

namespace {

using engine::animation::AnimSampler;
using engine::animation::Interpolation;

[[nodiscard]] AnimSampler two_key_sampler(glm::vec4 first, glm::vec4 last, Interpolation interp) {
    AnimSampler s;
    s.input = {0.0F, 1.0F};
    s.output = {first, last};
    s.interpolation = interp;
    return s;
}

TEST(AnimClip, LinearTranslationInterpolates) {
    const AnimSampler s =
        two_key_sampler({0, 0, 0, 0}, {10, 0, 0, 0}, Interpolation::linear);
    EXPECT_VEC_NEAR(s.sample_vec3(0.5F), glm::vec3(5, 0, 0), 1e-5F);
}

TEST(AnimClip, SamplingClampsPastBothEnds) {
    const AnimSampler s =
        two_key_sampler({0, 0, 0, 0}, {10, 0, 0, 0}, Interpolation::linear);
    EXPECT_VEC_NEAR(s.sample_vec3(-1.0F), glm::vec3(0, 0, 0), 1e-5F);
    EXPECT_VEC_NEAR(s.sample_vec3(5.0F), glm::vec3(10, 0, 0), 1e-5F);
}

TEST(AnimClip, StepHoldsThePreviousKeyUntilTheNext) {
    const AnimSampler s = two_key_sampler({1, 1, 1, 0}, {2, 2, 2, 0}, Interpolation::step);
    EXPECT_VEC_NEAR(s.sample_vec3(0.5F), glm::vec3(1, 1, 1), 1e-5F);
    EXPECT_VEC_NEAR(s.sample_vec3(1.0F), glm::vec3(2, 2, 2), 1e-5F);
}

TEST(AnimClip, RotationSlerpsInGltfXyzwOrder) {
    // identity -> 90 deg about Y; halfway is 45 deg about Y.
    const AnimSampler s = two_key_sampler({0, 0, 0, 1}, {0, 0.70710678F, 0, 0.70710678F},
                                          Interpolation::linear);
    const glm::quat expected(0.92387953F, 0.0F, 0.38268343F, 0.0F); // (w,x,y,z)
    EXPECT_SAME_ROTATION(s.sample_quat(0.5F), expected, 1e-4F);
}

// S1 audit B11: more input keys than output values must clamp to the last
// value instead of reading past the array.
TEST(AnimClip, ShortOutputClampsToTheLastValue) {
    AnimSampler s;
    s.input = {0.0F, 1.0F, 2.0F, 3.0F};
    s.output = {{1, 2, 3, 0}, {4, 5, 6, 0}};
    s.interpolation = Interpolation::linear;
    EXPECT_VEC_NEAR(s.sample_vec3(2.5F), glm::vec3(4, 5, 6), 1e-5F);
    EXPECT_VEC_NEAR(s.sample_vec3(9.0F), glm::vec3(4, 5, 6), 1e-5F);

    s.output = {{0, 0, 0, 1}};
    EXPECT_SAME_ROTATION(s.sample_quat(2.5F), glm::quat(1, 0, 0, 0), 1e-4F);
}

} // namespace

namespace {

// CUBICSPLINE: cubic Hermite through the values with the file's tangents
// (glTF 2.0 Appendix C), not a straight line between them.
TEST(AnimClip, CubicSplineFollowsTheHermiteCurve) {
    AnimSampler s;
    s.interpolation = Interpolation::cubic_spline;
    s.input = {0.0F, 2.0F};
    s.output = {{0, 0, 0, 0}, {1, 0, 0, 0}};
    s.in_tangents = {{0, 0, 0, 0}, {0, 0, 0, 0}};
    s.out_tangents = {{0, 0, 0, 0}, {0, 0, 0, 0}};
    // Flat tangents: smoothstep 3f^2 - 2f^3 between the values.
    for (const float f : {0.25F, 0.5F, 0.75F}) {
        EXPECT_VEC_NEAR(s.sample_vec3(2.0F * f), glm::vec3(3 * f * f - 2 * f * f * f, 0, 0), 1e-5F);
    }
    // Tangents are per second, scaled by the key spacing: an out-tangent of
    // 1/s over 2 s adds 2 * (f^3 - 2f^2 + f) at fraction f.
    s.out_tangents[0] = {1, 0, 0, 0};
    const float f = 0.25F;
    EXPECT_VEC_NEAR(s.sample_vec3(0.5F),
                    glm::vec3(3 * f * f - 2 * f * f * f + 2.0F * (f * f * f - 2 * f * f + f), 0, 0),
                    1e-5F);
    // Keys are hit exactly.
    EXPECT_VEC_NEAR(s.sample_vec3(2.0F), glm::vec3(1, 0, 0), 1e-6F);
}

TEST(AnimClip, CubicSplineRotationIsNormalized) {
    AnimSampler s;
    s.interpolation = Interpolation::cubic_spline;
    s.input = {0.0F, 1.0F};
    s.output = {{0, 0, 0, 1}, {0, 0.70710678F, 0, 0.70710678F}};
    s.in_tangents = {{0, 0, 0, 0}, {0, 0, 0, 0}};
    s.out_tangents = {{0, 0, 0, 0}, {0, 0, 0, 0}};
    const glm::quat q = s.sample_quat(0.5F);
    EXPECT_NEAR(glm::length(glm::vec4(q.x, q.y, q.z, q.w)), 1.0F, 1e-5F);
    EXPECT_GT(q.y, 0.0F);
}

// Morph weights samplers (#302): `weight_count` scalars per key, three
// groups per key for a cubic spline (glTF 2.0 Appendix C).
TEST(AnimClip, SamplesWeightsPerTarget) {
    engine::animation::AnimSampler smp;
    smp.input = {0.0F, 2.0F};
    smp.weight_count = 2;
    for (const float v : {0.0F, 1.0F, 1.0F, 3.0F}) smp.output.emplace_back(v, 0.0F, 0.0F, 0.0F);
    std::vector<float> out(3, -1.0F);
    smp.sample_weights(1.0F, out);
    EXPECT_FLOAT_EQ(out[0], 0.5F);
    EXPECT_FLOAT_EQ(out[1], 2.0F);
    EXPECT_FLOAT_EQ(out[2], -1.0F) << "past weight_count: left alone";
    smp.sample_weights(5.0F, out);
    EXPECT_FLOAT_EQ(out[1], 3.0F) << "clamped to the last key";

    smp.interpolation = engine::animation::Interpolation::step;
    smp.sample_weights(1.9F, out);
    EXPECT_FLOAT_EQ(out[0], 0.0F);

    // A spline with a non-zero out-tangent on key 0 of target 0.
    engine::animation::AnimSampler cubic;
    cubic.input = {0.0F, 1.0F};
    cubic.weight_count = 1;
    cubic.interpolation = engine::animation::Interpolation::cubic_spline;
    for (const float v : {0.0F, 0.0F, 1.0F, 0.0F, 1.0F, 0.0F}) {
        cubic.output.emplace_back(v, 0.0F, 0.0F, 0.0F);
    }
    std::vector<float> one(1);
    cubic.sample_weights(0.5F, one);
    // (f^3 - 2f^2 + f) * 1 + (-2f^3 + 3f^2) * 1 at f = 0.5: 0.125 + 0.5.
    EXPECT_NEAR(one[0], 0.625F, 1e-6F);
}

} // namespace
