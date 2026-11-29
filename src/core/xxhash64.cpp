// XXH64 — see include/engine/core/xxhash64.hpp. Follows the specification's
// steps by name: accumulator initialisation, stripe processing (32-byte
// stripes in four lanes), convergence, adding the input length, the
// remaining 8-, 4- and 1-byte inputs, and the final avalanche. Input words
// are read little-endian byte by byte, so the result does not depend on the
// host's byte order or on the data's alignment.

#include "engine/core/xxhash64.hpp"

namespace engine::core {

namespace {

constexpr std::uint64_t k_prime1 = 0x9E3779B185EBCA87ULL;
constexpr std::uint64_t k_prime2 = 0xC2B2AE3D27D4EB4FULL;
constexpr std::uint64_t k_prime3 = 0x165667B19E3779F9ULL;
constexpr std::uint64_t k_prime4 = 0x85EBCA77C2B2AE63ULL;
constexpr std::uint64_t k_prime5 = 0x27D4EB2F165667C5ULL;

[[nodiscard]] constexpr std::uint64_t rotl(std::uint64_t v, unsigned r) {
    return (v << r) | (v >> (64U - r));
}

[[nodiscard]] std::uint64_t read64(const std::byte* p) {
    std::uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(p[i])) << (8U * i);
    }
    return v;
}

[[nodiscard]] std::uint64_t read32(const std::byte* p) {
    std::uint64_t v = 0;
    for (unsigned i = 0; i < 4; ++i) {
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(p[i])) << (8U * i);
    }
    return v;
}

[[nodiscard]] constexpr std::uint64_t round(std::uint64_t acc, std::uint64_t lane) {
    acc += lane * k_prime2;
    acc = rotl(acc, 31);
    return acc * k_prime1;
}

[[nodiscard]] constexpr std::uint64_t merge_accumulator(std::uint64_t acc, std::uint64_t lane) {
    acc ^= round(0, lane);
    return acc * k_prime1 + k_prime4;
}

} // namespace

std::uint64_t xxhash64(std::span<const std::byte> data, std::uint64_t seed) {
    const std::byte* p = data.data();
    std::size_t      left = data.size();
    std::uint64_t    acc = 0;

    if (left >= 32) {
        std::uint64_t acc1 = seed + k_prime1 + k_prime2;
        std::uint64_t acc2 = seed + k_prime2;
        std::uint64_t acc3 = seed;
        std::uint64_t acc4 = seed - k_prime1;
        while (left >= 32) {
            acc1 = round(acc1, read64(p));
            acc2 = round(acc2, read64(p + 8));
            acc3 = round(acc3, read64(p + 16));
            acc4 = round(acc4, read64(p + 24));
            p += 32;
            left -= 32;
        }
        acc = rotl(acc1, 1) + rotl(acc2, 7) + rotl(acc3, 12) + rotl(acc4, 18);
        acc = merge_accumulator(acc, acc1);
        acc = merge_accumulator(acc, acc2);
        acc = merge_accumulator(acc, acc3);
        acc = merge_accumulator(acc, acc4);
    } else {
        acc = seed + k_prime5;
    }

    acc += static_cast<std::uint64_t>(data.size());

    while (left >= 8) {
        acc ^= round(0, read64(p));
        acc = rotl(acc, 27) * k_prime1 + k_prime4;
        p += 8;
        left -= 8;
    }
    if (left >= 4) {
        acc ^= read32(p) * k_prime1;
        acc = rotl(acc, 23) * k_prime2 + k_prime3;
        p += 4;
        left -= 4;
    }
    while (left > 0) {
        acc ^= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(*p)) * k_prime5;
        acc = rotl(acc, 11) * k_prime1;
        ++p;
        --left;
    }

    acc ^= acc >> 33U;
    acc *= k_prime2;
    acc ^= acc >> 29U;
    acc *= k_prime3;
    acc ^= acc >> 32U;
    return acc;
}

} // namespace engine::core
