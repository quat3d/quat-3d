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

// #425: NoContraction alone left MoltenVK compiling strict shaders with
// Metal fast math (170 m vista errors). With the float-controls option every
// entry point declares SignedZeroInfNanPreserve 32 (and the module the
// capability), which makes MoltenVK compile it in Metal's safe math mode.
TEST(SpirvStrictFloat, DeclaresSignedZeroInfNanPreserveOnEveryEntryPoint) {
    const std::vector<std::uint32_t> words =
        read_words(std::string(QUAT_COOKED_SHADER_DIR) + "/terrain_edit.spv");
    ASSERT_GT(words.size(), 5U) << "terrain_edit.spv not cooked";
    const engine::rhi::SpirvContractionCounts before = engine::rhi::spirv_contraction_counts(words);
    ASSERT_GT(before.entry_points, 0U);
    EXPECT_EQ(before.preserving_entry_points, 0U);
    EXPECT_FALSE(before.preserve_capability);

    const engine::rhi::StrictFloatOptions preserve{.preserve_signed_zero_inf_nan = true};
    auto strict = engine::rhi::spirv_forbid_contraction(words, preserve);
    ASSERT_TRUE(strict) << strict.error().message;
    const engine::rhi::SpirvContractionCounts after = engine::rhi::spirv_contraction_counts(*strict);
    EXPECT_EQ(after.no_contraction, after.arithmetic);
    EXPECT_TRUE(after.preserve_capability);
    EXPECT_EQ(after.preserving_entry_points, after.entry_points);
    // The capability (2 words), one mode per entry point (4 words each) and
    // the decorations; slangc emits SPIR-V 1.5, so no extension is needed.
    ASSERT_GE(words[1], 0x00010400U);
    EXPECT_EQ(strict->size(), words.size() + 2U + 4U * before.entry_points +
                                  3U * (before.arithmetic - before.no_contraction));

    auto again = engine::rhi::spirv_forbid_contraction(*strict, preserve);
    ASSERT_TRUE(again);
    EXPECT_EQ(*again, *strict); // idempotent

    // Before SPIR-V 1.4 the mode needs SPV_KHR_float_controls: OpExtension
    // with a 23-byte string, 1 + 6 words.
    std::vector<std::uint32_t> old_version = words;
    old_version[1] = 0x00010300U;
    auto with_ext = engine::rhi::spirv_forbid_contraction(old_version, preserve);
    ASSERT_TRUE(with_ext);
    EXPECT_EQ(with_ext->size(), strict->size() + 7U);
}

// #425: RoundingModeRTE 32 and DenormPreserve 32 pin what Vulkan otherwise
// leaves to the implementation (the CPU rounds to nearest even and keeps
// subnormals); each mode gets its capability once and every entry point
// declares it once.
TEST(SpirvStrictFloat, DeclaresEveryRequestedFloatControlsMode) {
    const std::vector<std::uint32_t> words =
        read_words(std::string(QUAT_COOKED_SHADER_DIR) + "/terrain_edit.spv");
    ASSERT_GT(words.size(), 5U) << "terrain_edit.spv not cooked";
    const engine::rhi::SpirvContractionCounts before = engine::rhi::spirv_contraction_counts(words);
    const engine::rhi::StrictFloatOptions all{.preserve_signed_zero_inf_nan = true,
                                              .rounding_rte = true,
                                              .denorm_preserve = true};
    auto strict = engine::rhi::spirv_forbid_contraction(words, all);
    ASSERT_TRUE(strict) << strict.error().message;
    const engine::rhi::SpirvContractionCounts after = engine::rhi::spirv_contraction_counts(*strict);
    EXPECT_TRUE(after.preserve_capability && after.rte_capability && after.denorm_capability);
    EXPECT_EQ(after.preserving_entry_points, after.entry_points);
    EXPECT_EQ(after.rte_entry_points, after.entry_points);
    EXPECT_EQ(after.denorm_entry_points, after.entry_points);
    EXPECT_EQ(strict->size(), words.size() + 3U * 2U + 3U * 4U * before.entry_points +
                                  3U * (before.arithmetic - before.no_contraction));
    auto again = engine::rhi::spirv_forbid_contraction(*strict, all);
    ASSERT_TRUE(again);
    EXPECT_EQ(*again, *strict); // idempotent

    // Only what is asked for: RTE alone adds no other mode.
    auto rte_only = engine::rhi::spirv_forbid_contraction(words, {.rounding_rte = true});
    ASSERT_TRUE(rte_only);
    const engine::rhi::SpirvContractionCounts r = engine::rhi::spirv_contraction_counts(*rte_only);
    EXPECT_EQ(r.rte_entry_points, r.entry_points);
    EXPECT_EQ(r.preserving_entry_points, 0U);
    EXPECT_EQ(r.denorm_entry_points, 0U);
}

TEST(SpirvStrictFloat, RefusesMalformedModules) {
    EXPECT_FALSE(engine::rhi::spirv_forbid_contraction(std::vector<std::uint32_t>{1, 2, 3}));
    std::vector<std::uint32_t> truncated = {0x07230203U, 0x00010500U, 0, 10, 0, (9U << 16U) | 71U, 1};
    EXPECT_FALSE(engine::rhi::spirv_forbid_contraction(truncated));
}

} // namespace
