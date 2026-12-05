#include "engine/rhi/spirv_validate.hpp"

#include <format>
#include <fstream>
#include <utility>

#include "engine/core/utf8_path.hpp"

namespace engine::rhi {

namespace {

constexpr std::size_t k_header_words = 5; // magic, version, generator, bound, schema

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

} // namespace

std::expected<void, core::Error> validate_spirv_structure(std::span<const std::uint32_t> words) {
    if (words.size() < k_header_words) {
        return fail(std::format("SPIR-V module is {} words, shorter than its {}-word header",
                                words.size(), k_header_words));
    }
    if (words[0] != k_spirv_magic) {
        return fail(std::format("SPIR-V magic number is {:#010x}, expected {:#010x}", words[0],
                                k_spirv_magic));
    }
    if (words[3] == 0) {
        return fail("SPIR-V id bound is 0");
    }
    std::size_t at = k_header_words;
    while (at < words.size()) {
        const std::uint32_t count = words[at] >> 16U;
        const std::uint32_t opcode = words[at] & 0xFFFFU;
        if (count == 0) {
            return fail(std::format("instruction at word {} (opcode {}) has a word count of 0", at,
                                    opcode));
        }
        const std::size_t remaining = words.size() - at;
        if (count > remaining) {
            return fail(std::format("instruction at word {} (opcode {}) wants {} words, {} remain: "
                                    "the module is truncated",
                                    at, opcode, count, remaining));
        }
        at += count;
    }
    return {};
}

std::expected<std::vector<std::uint32_t>, core::Error> read_spirv_file(const std::string& path) {
    std::ifstream file(core::path_from_utf8(path), std::ios::binary | std::ios::ate);
    if (!file) {
        return fail("cannot open SPIR-V file: " + path);
    }
    const std::streamsize bytes = file.tellg();
    if (bytes < 0) {
        return fail("failed reading the size of SPIR-V file: " + path);
    }
    if (bytes == 0 || bytes % 4 != 0) {
        return fail(std::format("invalid SPIR-V size ({} bytes, not a whole number of 4-byte "
                                "words): {}",
                                static_cast<long long>(bytes), path));
    }
    // Words are read in host byte order, which is what Vulkan requires of the
    // pCode of a shader module; a byte-swapped file fails the magic check.
    std::vector<std::uint32_t> words(static_cast<std::size_t>(bytes) / 4);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(words.data()), bytes);
    if (!file) {
        return fail("failed reading SPIR-V file: " + path);
    }
    if (auto ok = validate_spirv_structure(words); !ok) {
        return fail(ok.error().message + ": " + path);
    }
    return words;
}

} // namespace engine::rhi
