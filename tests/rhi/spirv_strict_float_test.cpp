// Strict float SPIR-V (G19.1): every float arithmetic result of a module gets
// NoContraction, idempotently, and malformed input is refused. Runs over the
// cooked terrain_edit.spv, the shader that needs it.

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "engine/rhi/spirv_strict_float.hpp"

namespace {

std::vector<std::uint32_t> read_words(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::uint32_t> words(bytes.size() / 4);
    std::memcpy(words.data(), bytes.data(), words.size() * 4);
    return words;
}

TEST(SpirvStrictFloat, DecoratesEveryFloatArithmeticResult) {
    const std::vector<std::uint32_t> words =
        read_words(std::string(QUAT_COOKED_SHADER_DIR) + "/terrain_edit.spv");
    ASSERT_GT(words.size(), 5U) << "terrain_edit.spv not cooked";
    const engine::rhi::SpirvContractionCounts before = engine::rhi::spirv_contraction_counts(words);
    EXPECT_GT(before.arithmetic, 50U);

    auto strict = engine::rhi::spirv_forbid_contraction(words);
    ASSERT_TRUE(strict) << strict.error().message;
    const engine::rhi::SpirvContractionCounts after = engine::rhi::spirv_contraction_counts(*strict);
    EXPECT_EQ(after.arithmetic, before.arithmetic);
    EXPECT_EQ(after.no_contraction, after.arithmetic);
    // Only decorations were added: 3 words per previously undecorated result.
    EXPECT_EQ(strict->size(),
              words.size() + 3U * (before.arithmetic - before.no_contraction));

    auto again = engine::rhi::spirv_forbid_contraction(*strict);
    ASSERT_TRUE(again);
    EXPECT_EQ(*again, *strict); // idempotent
}

TEST(SpirvStrictFloat, RefusesMalformedModules) {
    EXPECT_FALSE(engine::rhi::spirv_forbid_contraction(std::vector<std::uint32_t>{1, 2, 3}));
    std::vector<std::uint32_t> truncated = {0x07230203U, 0x00010500U, 0, 10, 0, (9U << 16U) | 71U, 1};
    EXPECT_FALSE(engine::rhi::spirv_forbid_contraction(truncated));
}

} // namespace
