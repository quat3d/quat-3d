#pragma once

// Little-endian fields and hex text for the pipeline cache file
// (pipeline_cache_envelope.cpp, pipeline_cache_store.cpp). Private to
// engine_rhi.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace engine::rhi::detail {

[[nodiscard]] inline std::uint64_t read_le(std::span<const std::byte> bytes, std::size_t offset,
                                           std::size_t width) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < width; ++i) {
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(bytes[offset + i]))
             << (8U * i);
    }
    return v;
}

[[nodiscard]] inline std::uint32_t read_le32(std::span<const std::byte> bytes, std::size_t offset) {
    return static_cast<std::uint32_t>(read_le(bytes, offset, 4));
}

inline void write_le(std::span<std::byte> bytes, std::size_t offset, std::uint64_t v,
                     std::size_t width) {
    for (std::size_t i = 0; i < width; ++i) {
        bytes[offset + i] = static_cast<std::byte>((v >> (8U * i)) & 0xFFU);
    }
}

[[nodiscard]] inline std::string hex32(std::uint32_t v) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out(8, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = digits[v & 0xFU];
        v >>= 4U;
    }
    return out;
}

[[nodiscard]] inline std::string hex_bytes(std::span<const std::uint8_t> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[b >> 4U]);
        out.push_back(digits[b & 0xFU]);
    }
    return out;
}

} // namespace engine::rhi::detail
