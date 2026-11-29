#pragma once

// Private noise primitives of the terrain generator (classic and vista
// synthesis): the deterministic PCG32 generator and seeded gradient (Perlin)
// noise, with an analytic-gradient variant for derivative-aware FBM.
//
// assets/shaders/lib/terrain_noise.slang mirrors these operation for
// operation (same association order, glm's mix formula) — keep them in sync.

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

namespace engine::terrain::detail {

// Deterministic RNG (PCG32) — never std::rand or hardware entropy: a saved
// seed must rebuild the identical world on every platform.
struct Pcg32 {
    std::uint64_t state = 0x853c49e6748fea9bULL;

    explicit Pcg32(std::uint64_t seed) {
        state = seed * 6364136223846793005ULL + 1442695040888963407ULL;
    }

    std::uint32_t next() {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto xorshifted = static_cast<std::uint32_t>(((state >> 18U) ^ state) >> 27U);
        const auto rot = static_cast<std::uint32_t>(state >> 59U);
        return (xorshifted >> rot) | (xorshifted << ((32U - rot) & 31U));
    }

    // Uniform float in [0, 1).
    float next_float() { return static_cast<float>(next() >> 8) * (1.0F / 16777216.0F); }
};

// A stateless integer hash (PCG's output permutation of one LCG step), for
// per-cell jitter that must not depend on evaluation order. Shader:
// terrain_noise.slang hash_u32.
[[nodiscard]] inline std::uint32_t hash_u32(std::uint32_t v) {
    const std::uint32_t state = v * 747796405U + 2891336453U;
    const std::uint32_t word = ((state >> ((state >> 28U) + 4U)) ^ state) * 277803737U;
    return (word >> 22U) ^ word;
}

// Uniform float in [0, 1) from a hash (24 bits, exact on every device).
[[nodiscard]] inline float hash_unit(std::uint32_t h) {
    return static_cast<float>(h >> 8U) * (1.0F / 16777216.0F);
}

// A value and its gradient with respect to the noise-space position.
struct NoiseSample {
    float     value = 0.0F;
    glm::vec2 grad{0.0F};
};

// Seeded gradient (Perlin) noise. The permutation table is shuffled from the
// seed; gradients are 8 fixed unit-ish directions (classic Perlin quality is
// ample for terrain FBM and far cheaper than simplex with analytic grads).
class GradientNoise {
public:
    explicit GradientNoise(const std::array<std::uint8_t, 256>& permutation) {
        for (std::size_t i = 0; i < 256; ++i) {
            perm_[i] = permutation[i];
            perm_[i + 256] = permutation[i];
        }
    }

    // Value in [-1, 1].
    [[nodiscard]] float sample(glm::vec2 p) const {
        const glm::vec2 pf = glm::floor(p);
        const auto xi = static_cast<std::int32_t>(pf.x) & 255;
        const auto zi = static_cast<std::int32_t>(pf.y) & 255;
        const glm::vec2 f = p - pf;
        const glm::vec2 u = f * f * (3.0F - 2.0F * f);

        const float g00 = dot_grad(hash(xi, zi), f);
        const float g10 = dot_grad(hash(xi + 1, zi), f - glm::vec2(1.0F, 0.0F));
        const float g01 = dot_grad(hash(xi, zi + 1), f - glm::vec2(0.0F, 1.0F));
        const float g11 = dot_grad(hash(xi + 1, zi + 1), f - glm::vec2(1.0F, 1.0F));
        // Perlin's gradient dot spans ~[-0.7, 0.7]; rescale toward [-1, 1].
        return glm::mix(glm::mix(g00, g10, u.x), glm::mix(g01, g11, u.x), u.y) * 1.42F;
    }

    // Value and analytic gradient (Quilez, "Value noise derivatives" /
    // "Gradient noise derivatives", iquilezles.org): the bilinear blend of
    // the corner ramps expanded as n = a + b u.x + c u.y + d u.x u.y, then
    // differentiated, with u' = 6 f (1 - f) for the cubic fade.
    [[nodiscard]] NoiseSample sample_grad(glm::vec2 p) const {
        const glm::vec2 pf = glm::floor(p);
        const auto xi = static_cast<std::int32_t>(pf.x) & 255;
        const auto zi = static_cast<std::int32_t>(pf.y) & 255;
        const glm::vec2 f = p - pf;
        const glm::vec2 u = f * f * (3.0F - 2.0F * f);
        const glm::vec2 du = 6.0F * f * (1.0F - f);

        const glm::vec2 ga = gradient(hash(xi, zi));
        const glm::vec2 gb = gradient(hash(xi + 1, zi));
        const glm::vec2 gc = gradient(hash(xi, zi + 1));
        const glm::vec2 gd = gradient(hash(xi + 1, zi + 1));
        const float va = dot2(ga, f);
        const float vb = dot2(gb, f - glm::vec2(1.0F, 0.0F));
        const float vc = dot2(gc, f - glm::vec2(0.0F, 1.0F));
        const float vd = dot2(gd, f - glm::vec2(1.0F, 1.0F));

        const float k1 = vb - va;
        const float k2 = vc - va;
        const float k4 = va - vb - vc + vd;
        NoiseSample s;
        s.value = (va + u.x * k1 + u.y * k2 + u.x * u.y * k4) * 1.42F;
        const glm::vec2 gk1 = gb - ga;
        const glm::vec2 gk2 = gc - ga;
        const glm::vec2 gk4 = ga - gb - gc + gd;
        const glm::vec2 g = ga + u.x * gk1 + u.y * gk2 + (u.x * u.y) * gk4 +
                            du * glm::vec2(k1 + u.y * k4, k2 + u.x * k4);
        s.grad = g * 1.42F;
        return s;
    }

private:
    [[nodiscard]] std::uint8_t hash(std::int32_t x, std::int32_t z) const {
        return perm_[static_cast<std::size_t>(perm_[static_cast<std::size_t>(x & 255)] + (z & 255))];
    }

    [[nodiscard]] static glm::vec2 gradient(std::uint8_t h) {
        // 8 gradient directions: axis + diagonal.
        constexpr std::array<glm::vec2, 8> grads{{{1.0F, 0.0F},
                                                  {-1.0F, 0.0F},
                                                  {0.0F, 1.0F},
                                                  {0.0F, -1.0F},
                                                  {0.70710678F, 0.70710678F},
                                                  {-0.70710678F, 0.70710678F},
                                                  {0.70710678F, -0.70710678F},
                                                  {-0.70710678F, -0.70710678F}}};
        return grads[h & 7U];
    }

    // glm::dot's order: x * x + y * y.
    [[nodiscard]] static float dot2(glm::vec2 a, glm::vec2 b) { return a.x * b.x + a.y * b.y; }

    [[nodiscard]] static float dot_grad(std::uint8_t h, glm::vec2 d) {
        return glm::dot(gradient(h), d);
    }

    std::array<std::uint8_t, 512> perm_{};
};

// Standard FBM in [-1, 1]-ish.
[[nodiscard]] inline float fbm(const GradientNoise& noise, glm::vec2 p, int octaves,
                               float lacunarity, float gain) {
    float value = 0.0F;
    float amplitude = 0.5F;
    float total = 0.0F;
    for (int i = 0; i < octaves; ++i) {
        value += amplitude * noise.sample(p);
        total += amplitude;
        p *= lacunarity;
        amplitude *= gain;
    }
    return value / total;
}

} // namespace engine::terrain::detail
