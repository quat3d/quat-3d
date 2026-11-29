#pragma once

// XXH64, the 64-bit xxHash: a fast non-cryptographic hash for detecting
// corrupted data (not for defending against someone who forges it).
//
// Algorithm: Yann Collet, "xxHash fast digest algorithm", XXH64 section of
// the specification (doc/xxhash_spec.md in github.com/Cyan4973/xxHash,
// version 0.1.1). Results match the reference XXH64(data, len, seed).

#include <cstddef>
#include <cstdint>
#include <span>

namespace engine::core {

[[nodiscard]] std::uint64_t xxhash64(std::span<const std::byte> data, std::uint64_t seed = 0);

} // namespace engine::core
