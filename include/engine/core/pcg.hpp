#pragma once

// pcg3d (Jarzynski & Olano 2020, "Hash Functions for GPU Rendering", JCGT
// 9(3)): a 3D -> 3D integer hash with good avalanche, identical on the CPU and
// in Slang (assets/shaders/lib/pcg.slang), so CPU references reproduce GPU
// hashes bit for bit.

#include <cstdint>

#include <glm/glm.hpp>

namespace engine::core {

[[nodiscard]] constexpr glm::uvec3 pcg3d(glm::uvec3 v) {
    v = v * 1664525U + 1013904223U;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v ^= v >> 16U;
    v.x += v.y * v.z;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    return v;
}

// The top 24 bits of `h` as a float in [0, 1) (exact on every platform).
[[nodiscard]] constexpr float unit_float(std::uint32_t h) {
    return static_cast<float>(h >> 8U) * (1.0F / 16777216.0F);
}

} // namespace engine::core
