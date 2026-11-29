#pragma once

// Exact float arithmetic shared by the terrain edit CPU reference and its GPU
// mirror (assets/shaders/terrain_edit.slang), so both produce the same bits
// (ROADMAP G19.1; review of #135).
//
// Vulkan guarantees correctly rounded float +, -, * (OpFAdd, OpFSub, OpFMul)
// once contraction into fused multiply-adds is forbidden (`precise` /
// NoContraction on the GPU, -ffp-contract=off for the CPU translation units),
// but not sqrt or division. Coverage therefore never divides, and takes its
// square root through correctly_rounded_sqrt: any estimate within a few ulps
// (the driver's sqrt) is corrected to the IEEE-754 round-to-nearest result by
// testing the true root against the midpoints next to the estimate exactly.
// The midpoint test is an exact sign of a short float sum, built from
// Dekker's product (Veltkamp split) and Knuth's TwoSum into a nonoverlapping
// expansion whose largest component carries the sign:
//   T. J. Dekker, "A floating-point technique for extending the available
//   precision", Numerische Mathematik 18 (1971);
//   J. R. Shewchuk, "Adaptive Precision Floating-Point Arithmetic and Fast
//   Robust Geometric Predicates", Discrete & Computational Geometry 18 (1997).
// A square root never falls exactly on a midpoint between two floats, so the
// strict comparisons decide every case.

#include <bit>
#include <cstdint>

namespace engine::terrain::edit_math {

// a + b = sum + err exactly (Knuth's TwoSum).
struct Two {
    float hi = 0.0F;
    float lo = 0.0F;
};
[[nodiscard]] inline Two two_sum(float a, float b) {
    const float s = a + b;
    const float bb = s - a;
    const float err = (a - (s - bb)) + (b - bb);
    return {s, err};
}

// a * a = hi + lo exactly (Dekker, Veltkamp split with 2^12 + 1).
[[nodiscard]] inline Two two_square(float a) {
    const float c = 4097.0F * a;
    const float ahi = c - (c - a);
    const float alo = a - ahi;
    const float p = a * a;
    const float q = ((ahi * ahi - p) + 2.0F * ahi * alo) + alo * alo;
    return {p, q};
}

// Sign (-1, 0, 1) of t[0] + ... + t[n-1], exactly: the terms are grown into a
// nonoverlapping expansion (Shewchuk's Grow-Expansion), whose largest nonzero
// component has the sign of the whole sum.
[[nodiscard]] inline int exact_sign(const float* t, int n) {
    float e[8]{};
    int m = 0;
    for (int k = 0; k < n; ++k) {
        float q = t[k];
        for (int i = 0; i < m; ++i) {
            const Two s = two_sum(q, e[i]);
            e[i] = s.lo;
            q = s.hi;
        }
        e[m++] = q;
    }
    for (int i = m - 1; i >= 0; --i) {
        if (e[i] > 0.0F) return 1;
        if (e[i] < 0.0F) return -1;
    }
    return 0;
}

// sign(x - (s + h)^2) = sign(x - s^2 - 2 s h - h^2), with s^2 split exactly
// and 2 s h, h^2 exact (h is a power of two).
[[nodiscard]] inline int midpoint_side(float x, float s, float h) {
    const Two sq = two_square(s);
    const float t[5] = {x, -sq.hi, -sq.lo, -2.0F * s * h, -(h * h)};
    return exact_sign(t, 5);
}

// The correctly rounded square root of x (finite, >= 0, normal or zero)
// from an estimate within a few ulps of it.
[[nodiscard]] inline float correctly_rounded_sqrt(float x, float estimate) {
    if (!(x > 0.0F)) return 0.0F;
    float s = estimate;
    for (int step = 0; step < 8; ++step) {
        const std::uint32_t bits = std::bit_cast<std::uint32_t>(s);
        const float up = std::bit_cast<float>(bits + 1U);
        const float down = std::bit_cast<float>(bits - 1U);
        if (midpoint_side(x, s, 0.5F * (up - s)) > 0) {
            s = up; // the root lies above the upper midpoint
        } else if (midpoint_side(x, s, -0.5F * (s - down)) < 0) {
            s = down; // ... below the lower one
        } else {
            break;
        }
    }
    return s;
}

} // namespace engine::terrain::edit_math
