// #673: the convolution steps of a DynamicIbl cycle never exceed their slice,
// cover every face of every map exactly once, and are even enough that no
// step is a burst (the unsliced irradiance step was about 4x the mean).

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <string>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>

#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/ibl_schedule.hpp"

namespace {

namespace r = engine::renderer;

std::string shader_text(const std::string& file) {
    std::ifstream f(std::string(QUAT_SHADER_SOURCE_DIR) + "/" + file);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

TEST(IblSchedule, EveryFaceOfEveryMapIsWrittenExactlyOnceInOrder) {
    std::map<std::tuple<int, std::uint32_t, std::uint32_t>, int> written; // kind, mip, face
    r::IblConvKind last_kind = r::IblConvKind::irradiance;
    std::uint32_t last_mip = 0;
    bool seen_prefilter = false;
    for (const r::IblConvStep& s : r::ibl_convolution_schedule()) {
        ASSERT_GT(s.face_count, 0U);
        ASSERT_LE(s.face_first + s.face_count, 6U);
        for (std::uint32_t f = s.face_first; f < s.face_first + s.face_count; ++f) {
            ++written[{static_cast<int>(s.kind), s.mip, f}];
        }
        // Irradiance first, then the mips in increasing order.
        if (s.kind == r::IblConvKind::prefilter) {
            if (seen_prefilter) EXPECT_GE(s.mip, last_mip);
            seen_prefilter = true;
            last_mip = s.mip;
        } else {
            EXPECT_FALSE(seen_prefilter) << "irradiance after a prefilter step";
        }
        last_kind = s.kind;
    }
    EXPECT_EQ(last_kind, r::IblConvKind::prefilter);
    for (std::uint32_t f = 0; f < 6; ++f) {
        EXPECT_EQ((written[{static_cast<int>(r::IblConvKind::irradiance), 0, f}]), 1) << f;
        for (std::uint32_t mip = 0; mip < r::prefilter_mip_count; ++mip) {
            EXPECT_EQ((written[{static_cast<int>(r::IblConvKind::prefilter), mip, f}]), 1)
                << "mip " << mip << " face " << f;
        }
    }
    EXPECT_EQ(written.size(), 6U * (1U + r::prefilter_mip_count));
    // The first prefilter step opens the set (mip 0), the last closes it.
    const auto steps = r::ibl_convolution_schedule();
    const auto first_pre = std::find_if(steps.begin(), steps.end(), [](const r::IblConvStep& s) {
        return s.kind == r::IblConvKind::prefilter;
    });
    ASSERT_NE(first_pre, steps.end());
    EXPECT_EQ(first_pre->mip, 0U);
    EXPECT_EQ(steps.back().mip, r::prefilter_mip_count - 1);
}

TEST(IblSchedule, NoStepExceedsItsSliceAndTheStepsAreEven) {
    std::uint64_t total = 0;
    std::uint64_t worst = 0;
    for (const r::IblConvStep& s : r::ibl_convolution_schedule()) {
        EXPECT_LE(s.samples, r::k_ibl_slice_samples)
            << "kind " << static_cast<int>(s.kind) << " mip " << s.mip;
        // The recorded work is the model's: texels x reads per texel.
        const std::uint64_t size = s.kind == r::IblConvKind::irradiance
                                       ? r::ibl_irradiance_size
                                       : (r::ibl_prefilter_size >> s.mip);
        const std::uint64_t per_texel =
            s.kind == r::IblConvKind::irradiance ? r::ibl_irradiance_samples_per_texel()
                                                 : (s.mip == 0 ? 1 : r::k_ibl_prefilter_samples);
        EXPECT_EQ(s.samples, size * size * per_texel * s.face_count);
        total += s.samples;
        worst = std::max(worst, s.samples);
    }
    const auto steps = r::ibl_convolution_schedule();
    const double mean = static_cast<double>(total) / static_cast<double>(steps.size());
    // Unsliced (the irradiance and each mip a step) the worst step was 4.1x
    // the mean; now it is 1.3x.
    EXPECT_LT(static_cast<double>(worst) / mean, 1.5);
    // The irradiance is 6 slices (a face each), not one.
    EXPECT_GE(steps.size(), 12U);
}

// The env bake (#673): every 8x8 block of the cube is baked by exactly one
// step of the cycle, the steps take the same number of blocks, and each step
// spreads them evenly over the six faces, which is what makes the steps cost
// alike whatever the sky looks like.
TEST(IblSchedule, EnvBlocksAreBakedOnceAndSpreadEvenlyOverTheFaces) {
    constexpr std::uint32_t phases = r::k_ibl_env_phases;
    constexpr std::uint32_t per_face = r::k_ibl_env_blocks / 6;
    std::vector<int> baked(r::k_ibl_env_blocks, 0);
    for (std::uint32_t phase = 0; phase < phases; ++phase) {
        std::array<std::uint32_t, 6> faces{};
        std::uint32_t count = 0;
        for (std::uint32_t group = 0; group < r::k_ibl_env_blocks / phases; ++group) {
            const std::uint32_t block = r::ibl_env_block(phase, phases, group);
            ASSERT_LT(block, r::k_ibl_env_blocks);
            ++baked[block];
            ++faces[block / per_face];
            ++count;
        }
        EXPECT_EQ(count, r::k_ibl_env_blocks / phases);
        for (const std::uint32_t f : faces) {
            // 1024 blocks a face over 24 phases: 42 or 43 of a step's 256 each.
            EXPECT_GE(f, per_face / phases) << "phase " << phase;
            EXPECT_LE(f, per_face / phases + 1) << "phase " << phase;
        }
    }
    for (std::uint32_t b = 0; b < r::k_ibl_env_blocks; ++b) EXPECT_EQ(baked[b], 1) << b;
    // Step 0 bakes texel (0, 0) of face 0 (block 0): the exponent the later steps read back.
    EXPECT_EQ(r::ibl_env_block(0, phases, 0), 0U);
}

// The C++ model and the shaders' constants must agree: the work estimate is
// only as good as the numbers it is built from.
TEST(IblSchedule, ModelConstantsMatchTheShaders) {
    const std::string irr = shader_text("ibl_irradiance.slang");
    std::smatch m;
    ASSERT_TRUE(std::regex_search(irr, m, std::regex(R"(float sample_delta = ([0-9.]+);)")));
    EXPECT_FLOAT_EQ(std::stof(m[1].str()), r::k_ibl_irradiance_delta);
    const std::string pre = shader_text("ibl_prefilter.slang");
    ASSERT_TRUE(std::regex_search(pre, m, std::regex(R"(PREFILTER_SAMPLES = ([0-9]+)u;)")));
    EXPECT_EQ(static_cast<std::uint32_t>(std::stoul(m[1].str())), r::k_ibl_prefilter_samples);
    EXPECT_EQ(r::ibl_irradiance_samples_per_texel(), 126U * 32U);
}

} // namespace
