#pragma once

// Shared randomness and placement helpers of the scatter domains (private;
// ROADMAP R9.2 / R9.5). Integer-only generators (PCG32, SplitMix64), so
// sequences are identical on every platform; floats are built from their bits
// exactly. See include/engine/scene/scatter_domains.hpp.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "engine/scene/scatter_domains.hpp"

namespace engine::scene::scatter_detail {

// PCG32 (M. E. O'Neill, "PCG: A Family of Simple Fast Space-Efficient
// Statistically Good Algorithms for Random Number Generation", 2014;
// pcg32_random_r): a fixed, platform-independent sequence per (seed, stream)
// — unlike the standard distributions, whose output is implementation-defined.
class Pcg32 {
public:
    Pcg32(std::uint64_t seed, std::uint64_t stream) : inc_((stream << 1U) | 1U) {
        (void)next();
        state_ += seed;
        (void)next();
    }

    std::uint32_t next() {
        const std::uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        const auto xorshifted = static_cast<std::uint32_t>(((old >> 18U) ^ old) >> 27U);
        const auto rot = static_cast<std::uint32_t>(old >> 59U);
        return (xorshifted >> rot) | (xorshifted << ((32U - rot) & 31U));
    }

    // Uniform in [0, 1) with 24 bits of precision (exact in a float).
    float unit() { return static_cast<float>(next() >> 8U) * (1.0F / 16777216.0F); }

    // Uniform integer in [0, bound), unbiased (Lemire's multiply-shift with
    // rejection). bound > 0.
    std::uint32_t below(std::uint32_t bound) {
        std::uint64_t m = static_cast<std::uint64_t>(next()) * bound;
        auto low = static_cast<std::uint32_t>(m);
        if (low < bound) {
            const std::uint32_t threshold = (0U - bound) % bound;
            while (low < threshold) {
                m = static_cast<std::uint64_t>(next()) * bound;
                low = static_cast<std::uint32_t>(m);
            }
        }
        return static_cast<std::uint32_t>(m >> 32U);
    }

private:
    std::uint64_t state_ = 0;
    std::uint64_t inc_;
};

// SplitMix64 (Steele, Lea & Flood, "Fast Splittable Pseudorandom Number
// Generators", OOPSLA 2014): a stateless hash for per-candidate randomness.
[[nodiscard]] inline std::uint64_t splitmix64(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27U)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31U);
}

// Uniform in [0, 1) from the top 24 bits (exact in a float).
[[nodiscard]] inline float unit_from_bits(std::uint64_t bits) {
    return static_cast<float>(bits >> 40U) * (1.0F / 16777216.0F);
}

// A hash of several words, for per-candidate keys.
[[nodiscard]] inline std::uint64_t mix(std::uint64_t a, std::uint64_t b) {
    return splitmix64(a ^ (splitmix64(b) + 0x632BE59BD9B4E019ULL));
}

[[nodiscard]] inline std::uint32_t float_bits(float f) {
    f += 0.0F; // -0 -> +0
    std::uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof bits);
    return bits;
}

// Stream tags of the scatter domains (distinct from R9.2's).
constexpr std::uint64_t k_stream_curve = 0x5CA77E50101ULL;
constexpr std::uint64_t k_stream_surface = 0x5CA77E50201ULL;
constexpr std::uint64_t k_stream_brush = 0x5CA77E50301ULL;

// The random draws of one placement, all from one 64-bit key.
struct PlacementDraws {
    float scale = 0.0F;  // [0, 1)
    float yaw = 0.0F;    // [0, 1) turns
    float mirror = 0.0F; // [0, 1)
    float across = 0.0F; // [0, 1)
    float extra = 0.0F;  // [0, 1)
};
[[nodiscard]] inline PlacementDraws draws(std::uint64_t key) {
    const std::uint64_t h0 = splitmix64(key);
    const std::uint64_t h1 = splitmix64(h0);
    const std::uint64_t h2 = splitmix64(h1);
    const std::uint64_t h3 = splitmix64(h2);
    const std::uint64_t h4 = splitmix64(h3);
    return {unit_from_bits(h0), unit_from_bits(h1), unit_from_bits(h2), unit_from_bits(h3),
            unit_from_bits(h4)};
}

// Rotation by `turns` about +Y.
[[nodiscard]] inline glm::quat yaw_quat(float turns) {
    const glm::vec2 sc = turn_sincos(turns * 0.5F); // half angle
    return {sc.y, 0.0F, sc.x, 0.0F};
}

// cos(deg), deterministic.
[[nodiscard]] inline float cos_deg(float deg) { return turn_sincos(deg * (1.0F / 360.0F)).y; }

// A unit vector, or `fallback` for a (near) zero one.
[[nodiscard]] inline glm::vec3 unit_or(const glm::vec3& v, const glm::vec3& fallback) {
    const float l2 = glm::dot(v, v);
    if (!(l2 > 1e-12F)) return fallback;
    return v / std::sqrt(l2);
}

// Shortest-arc rotation taking +Y to the unit vector `up`.
[[nodiscard]] glm::quat tilt_from_y(const glm::vec3& up);

// A rotation from an orthonormal basis (columns X, Y, Z), deterministic.
[[nodiscard]] glm::quat basis_quat(const glm::vec3& x, const glm::vec3& y, const glm::vec3& z);

// True when the ground at `g` passes the style's slope and height limits.
[[nodiscard]] bool ground_ok(const ScatterStyle& style, const GroundSample& g);

// The placement at `ground_pos` with base orientation `base` (yaw / tangent
// already applied, about world up), tilted toward `normal` by
// align_to_normal, scaled and lifted per the style.
[[nodiscard]] ScatterPlacement place(const ScatterStyle& style, const glm::vec3& ground_pos,
                                     const glm::vec3& normal, const glm::quat& base,
                                     const PlacementDraws& d);

// A uniform grid over world positions for minimum-spacing tests (XZ or 3D).
class SpacingGrid {
public:
    SpacingGrid(float spacing, bool use_y) : r_(spacing), use_y_(use_y) {}
    [[nodiscard]] bool active() const { return r_ > 0.0F; }
    // No inserted point within the spacing of `p`.
    [[nodiscard]] bool fits(const glm::vec3& p) const;
    void insert(const glm::vec3& p);

private:
    [[nodiscard]] std::uint64_t cell_key(std::int64_t x, std::int64_t y, std::int64_t z) const;
    [[nodiscard]] std::int64_t cell_of(float v) const;
    float r_ = 0.0F;
    bool  use_y_ = false;
    std::vector<glm::vec3> points_;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> cells_;
};

} // namespace engine::scene::scatter_detail
