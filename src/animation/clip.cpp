// Animation clip sampling (Phase 5, Slice 5.2).

#include "engine/animation/clip.hpp"

#include <algorithm>

#include <glm/gtc/quaternion.hpp>

namespace engine::animation {

namespace {

// Locate the keyframe segment containing `t`: indices i0/i1 and the in-segment
// fraction f in [0,1]. Clamps to the first/last key outside the range.
struct Segment {
    std::size_t i0 = 0;
    std::size_t i1 = 0;
    float       f = 0.0F;
};

[[nodiscard]] Segment locate(const std::vector<float>& input, float t) {
    if (input.size() <= 1 || t <= input.front()) {
        return {0, 0, 0.0F};
    }
    if (t >= input.back()) {
        const std::size_t last = input.size() - 1;
        return {last, last, 0.0F};
    }
    // First key after t (input is ascending; t is inside the range here).
    const auto i1 = static_cast<std::size_t>(
        std::upper_bound(input.begin(), input.end(), t) - input.begin());
    const std::size_t i0 = i1 - 1;
    const float span = input[i1] - input[i0];
    const float f = span > 0.0F ? (t - input[i0]) / span : 0.0F;
    return {i0, i1, f};
}

// Keyframe indices come from `input`; a malformed asset can carry fewer
// output values than input keys, so clamp them to the output array.
[[nodiscard]] Segment clamp_to_output(Segment s, std::size_t output_size) {
    const std::size_t last = output_size - 1;
    if (s.i0 > last) s.i0 = last;
    if (s.i1 > last) s.i1 = last;
    return s;
}

// Cubic Hermite spline between keys i0 and i1 (glTF 2.0 Appendix C):
//   p(f) = (2f^3 - 3f^2 + 1) v0 + d (f^3 - 2f^2 + f) b0
//        + (-2f^3 + 3f^2) v1 + d (f^3 - f^2) a1
// with v the values, b0 the out-tangent of i0, a1 the in-tangent of i1 and
// d the time between the keys.
[[nodiscard]] glm::vec4 hermite(const AnimSampler& smp, const Segment& s,
                                const std::vector<float>& input) {
    const float f = s.f;
    const float f2 = f * f;
    const float f3 = f2 * f;
    const float d = input[s.i1] - input[s.i0];
    return (2.0F * f3 - 3.0F * f2 + 1.0F) * smp.output[s.i0] +
           d * (f3 - 2.0F * f2 + f) * smp.out_tangents[s.i0] +
           (-2.0F * f3 + 3.0F * f2) * smp.output[s.i1] + d * (f3 - f2) * smp.in_tangents[s.i1];
}

[[nodiscard]] bool cubic(const AnimSampler& smp, const Segment& s) {
    return smp.interpolation == Interpolation::cubic_spline && s.i1 < smp.in_tangents.size() &&
           s.i0 < smp.out_tangents.size();
}

} // namespace

glm::vec3 AnimSampler::sample_vec3(float t) const {
    if (output.empty()) return glm::vec3(0.0F);
    const Segment s = clamp_to_output(locate(input, t), output.size());
    const glm::vec3 a(output[s.i0]);
    if (interpolation == Interpolation::step || s.i0 == s.i1) {
        return a;
    }
    if (cubic(*this, s)) return glm::vec3(hermite(*this, s, input));
    return glm::mix(a, glm::vec3(output[s.i1]), s.f);
}

glm::quat AnimSampler::sample_quat(float t) const {
    if (output.empty()) return glm::quat(1.0F, 0.0F, 0.0F, 0.0F);
    const Segment s = clamp_to_output(locate(input, t), output.size());
    // glTF stores quaternions as (x, y, z, w); glm::quat ctor is (w, x, y, z).
    const glm::quat a(output[s.i0].w, output[s.i0].x, output[s.i0].y, output[s.i0].z);
    if (interpolation == Interpolation::step || s.i0 == s.i1) {
        return glm::normalize(a);
    }
    if (cubic(*this, s)) {
        const glm::vec4 q = hermite(*this, s, input);
        return glm::normalize(glm::quat(q.w, q.x, q.y, q.z));
    }
    const glm::quat b(output[s.i1].w, output[s.i1].x, output[s.i1].y, output[s.i1].z);
    return glm::normalize(glm::slerp(a, b, s.f));
}

void AnimSampler::sample_weights(float t, std::span<float> out) const {
    const bool spline = interpolation == Interpolation::cubic_spline;
    const std::size_t width = weight_count;
    const std::size_t stride = spline ? 3 * width : width;
    const std::size_t n = std::min(out.size(), width);
    if (n == 0 || input.empty()) return;
    const std::size_t keys = std::min(input.size(), output.size() / stride);
    if (keys == 0) return;
    Segment s = locate(input, t);
    s.i0 = std::min(s.i0, keys - 1);
    s.i1 = std::min(s.i1, keys - 1);
    // Key `key`'s weight `i` in group `group` (0 in-tangent, 1 value,
    // 2 out-tangent for a spline; 0 value otherwise).
    const auto at = [&](std::size_t key, std::size_t group, std::size_t i) {
        return output[key * stride + group * width + i].x;
    };
    const std::size_t value = spline ? 1 : 0;
    const float f = s.f;
    const float d = input[s.i1] - input[s.i0];
    for (std::size_t i = 0; i < n; ++i) {
        const float a = at(s.i0, value, i);
        if (interpolation == Interpolation::step || s.i0 == s.i1) {
            out[i] = a;
        } else if (spline) { // Appendix C, as hermite() above
            const float f2 = f * f;
            const float f3 = f2 * f;
            out[i] = (2.0F * f3 - 3.0F * f2 + 1.0F) * a + d * (f3 - 2.0F * f2 + f) * at(s.i0, 2, i) +
                     (-2.0F * f3 + 3.0F * f2) * at(s.i1, value, i) + d * (f3 - f2) * at(s.i1, 0, i);
        } else {
            out[i] = a + (at(s.i1, value, i) - a) * f;
        }
    }
}

} // namespace engine::animation
