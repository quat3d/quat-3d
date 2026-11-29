// XXH64 against the reference implementation (python-xxhash 3.x, which wraps
// the reference C library): every length class the algorithm treats
// differently (empty, 1-3 single bytes, 4-byte and 8-byte tails, exactly one
// and several 32-byte stripes), with seed 0 and a nonzero seed.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "engine/core/xxhash64.hpp"

namespace {

struct Vector {
    std::size_t   length;
    std::uint64_t seed0;
    std::uint64_t seeded;
};

constexpr std::uint64_t k_seed = 0x9E3779B97F4A7C15ULL;

// data[i] = (i * 7 + 3) & 0xFF, truncated to `length`.
constexpr std::array<Vector, 14> k_vectors{{
    {0, 0xef46db3751d8e999ULL, 0xc4349fc93c010000ULL},
    {1, 0x1f25c8d0bc1f4bb6ULL, 0x79826bcd749d267aULL},
    {3, 0x31d2363f52e564c9ULL, 0x78efd77575e26575ULL},
    {4, 0x9bb64b7d66ee9fdaULL, 0x6f0a6c97d68bf353ULL},
    {7, 0x9a7b149959ce60d8ULL, 0xd97ede93c9d66a0dULL},
    {8, 0xdab99d95c6f90092ULL, 0xa2f1e28437a78a1bULL},
    {15, 0x1b47cb8243cc8e32ULL, 0xe2ec50a544faec61ULL},
    {31, 0xa2aa5f33cc4a6119ULL, 0x755437271d1d0a84ULL},
    {32, 0x23c3c17ef790fd97ULL, 0xbf624b932c090428ULL},
    {33, 0x50a7cfc7ba588784ULL, 0x7aceaf1e9d34ea35ULL},
    {63, 0x5e3e54b431c7493cULL, 0x2c8ddce5c85d0d9dULL},
    {64, 0x0eb64b3ef6eeb01fULL, 0x4af341f14e3a6fc9ULL},
    {100, 0xa61f8d4c170fe531ULL, 0xf6d8f65c625abb4fULL},
    {300, 0x240004dbee0ba6dcULL, 0x4724ccb36f2aee62ULL},
}};

TEST(XxHash64, MatchesTheReferenceImplementation) {
    std::vector<std::byte> data(300);
    for (std::size_t i = 0; i < data.size(); ++i) {
        data[i] = static_cast<std::byte>((i * 7 + 3) & 0xFFU);
    }
    for (const Vector& v : k_vectors) {
        const std::span<const std::byte> in = std::span(data).first(v.length);
        EXPECT_EQ(engine::core::xxhash64(in), v.seed0) << v.length;
        EXPECT_EQ(engine::core::xxhash64(in, k_seed), v.seeded) << v.length;
    }
}

TEST(XxHash64, AnySingleBitFlipChangesTheHash) {
    std::vector<std::byte> data(97, std::byte{0x5A});
    const std::uint64_t base = engine::core::xxhash64(data);
    for (std::size_t i = 0; i < data.size(); ++i) {
        data[i] ^= std::byte{0x01};
        EXPECT_NE(engine::core::xxhash64(data), base) << i;
        data[i] ^= std::byte{0x01};
    }
}

} // namespace
