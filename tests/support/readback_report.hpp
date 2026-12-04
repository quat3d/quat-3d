// Failure messages for GPU read-backs (issue #554): a test that reads an image
// back and finds it empty says what it did find, so a failure on a driver that
// isn't at hand (an NVIDIA L4 on Modal) explains itself from the log alone.
// Stream describe_depth / describe_rgba8 / describe_rgba16f after the assert.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>

#include "support/render_readback.hpp"

namespace quat::test {

// A depth read-back (one float per texel, row-major): its range, how many
// texels differ from the value the pass cleared to, and the first one that does.
[[nodiscard]] inline std::string describe_depth(std::span<const float> depth, VkExtent2D extent,
                                                float expected_clear = 1.0F) {
    if (depth.empty()) return "depth read-back: empty";
    const auto [lo, hi] = std::minmax_element(depth.begin(), depth.end());
    std::size_t differing = 0;
    std::size_t first = depth.size();
    for (std::size_t i = 0; i < depth.size(); ++i) {
        if (depth[i] == expected_clear) continue;
        ++differing;
        if (first == depth.size()) first = i;
    }
    std::string out = std::format(
        "depth read-back {}x{}: min {:.9g}, max {:.9g}, clear expected {:.9g}; {} of {} texels "
        "differ from it",
        extent.width, extent.height, *lo, *hi, expected_clear, differing, depth.size());
    if (first != depth.size()) {
        out += std::format(" (first: texel ({}, {}) = {:.9g})",
                           first % extent.width, first / extent.width, depth[first]);
    }
    return out;
}

// An RGBA8 read-back: per-channel range and how many pixels are all zero.
[[nodiscard]] inline std::string describe_rgba8(const HostImage& image) {
    glm::ivec4 lo(255), hi(0);
    std::size_t zero = 0;
    const std::size_t count = static_cast<std::size_t>(image.extent.width) * image.extent.height;
    for (std::uint32_t y = 0; y < image.extent.height; ++y) {
        for (std::uint32_t x = 0; x < image.extent.width; ++x) {
            const glm::ivec4 p = image.rgba8(x, y);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
            zero += p == glm::ivec4(0) ? 1 : 0;
        }
    }
    return std::format("RGBA8 read-back {}x{}: min ({}, {}, {}, {}), max ({}, {}, {}, {}), {} of "
                       "{} pixels all zero",
                       image.extent.width, image.extent.height, lo.x, lo.y, lo.z, lo.w, hi.x, hi.y,
                       hi.z, hi.w, zero, count);
}

// An RGBA16F read-back: per-channel range of the finite values, and the
// number of NaN / infinite texels.
[[nodiscard]] inline std::string describe_rgba16f(const HostImage& image) {
    glm::vec4 lo(1e30F), hi(-1e30F);
    std::size_t non_finite = 0;
    for (std::uint32_t y = 0; y < image.extent.height; ++y) {
        for (std::uint32_t x = 0; x < image.extent.width; ++x) {
            const glm::vec4 p = image.rgba16f(x, y);
            if (glm::any(glm::isnan(p)) || glm::any(glm::isinf(p))) {
                ++non_finite;
                continue;
            }
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    }
    return std::format("RGBA16F read-back {}x{}: min ({:.6g}, {:.6g}, {:.6g}, {:.6g}), max "
                       "({:.6g}, {:.6g}, {:.6g}, {:.6g}), {} non-finite pixels",
                       image.extent.width, image.extent.height, lo.x, lo.y, lo.z, lo.w, hi.x, hi.y,
                       hi.z, hi.w, non_finite);
}

} // namespace quat::test
