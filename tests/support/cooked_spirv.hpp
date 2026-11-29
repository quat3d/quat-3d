#pragma once

// Shared helpers for tests that inspect the cooked SPIR-V under
// QUAT_COOKED_SHADER_DIR (pass shaders and materials).

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace quat_test {

inline constexpr std::uint32_t k_spirv_magic = 0x07230203U;

struct CookedSpirv {
    std::filesystem::path      path;
    std::vector<std::uint32_t> words; // empty when the file is not whole words
};

// Every .spv below `dir` (recursive). Empty when the directory is missing.
[[nodiscard]] inline std::vector<CookedSpirv> load_cooked_spirv(const std::filesystem::path& dir) {
    std::vector<CookedSpirv> out;
    std::error_code          ec;
    if (!std::filesystem::is_directory(dir, ec)) return out;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
        if (entry.path().extension() != ".spv") continue;
        std::ifstream     in(entry.path(), std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(in)), {});
        CookedSpirv       module{entry.path(), {}};
        if (bytes.size() % 4 == 0) {
            module.words.resize(bytes.size() / 4);
            std::memcpy(module.words.data(), bytes.data(), bytes.size());
        }
        out.push_back(std::move(module));
    }
    return out;
}

// A SPIR-V literal string of `word_count` words: UTF-8, NUL-terminated and
// NUL-padded to a word boundary. Stops at the first NUL or the end.
[[nodiscard]] inline std::string spirv_literal(const std::uint32_t* words, std::size_t word_count) {
    const std::string_view raw(reinterpret_cast<const char*>(words), word_count * 4U);
    return std::string(raw.substr(0, raw.find('\0')));
}

} // namespace quat_test
