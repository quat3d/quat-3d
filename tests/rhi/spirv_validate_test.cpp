// #630: a cooked shader that arrives truncated is refused at load, naming the
// file, instead of reaching the driver ("SPIR-V parsing FAILED", no module
// name). CPU-only; also walks every cooked .spv the build produced.

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "engine/rhi/spirv_validate.hpp"

namespace {

namespace rhi = engine::rhi;
namespace fs = std::filesystem;

constexpr std::uint32_t op(std::uint32_t opcode, std::uint32_t count) { return (count << 16U) | opcode; }

// A tiny well-formed module: header, OpCapability Shader, OpMemoryModel
// Logical GLSL450.
std::vector<std::uint32_t> tiny_module() {
    return {rhi::k_spirv_magic, 0x00010600U, 0U, 1U, 0U,
            op(17, 2), 1U,         // OpCapability Shader
            op(14, 3), 0U, 1U};    // OpMemoryModel Logical GLSL450
}

void write_words(const fs::path& path, const std::vector<std::uint32_t>& words, std::size_t keep) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(words.data()),
              static_cast<std::streamsize>(keep * sizeof(std::uint32_t)));
}

TEST(SpirvValidate, AWellFormedModulePasses) {
    EXPECT_TRUE(rhi::validate_spirv_structure(tiny_module()).has_value());
    // A module with no instructions after the header is structurally fine.
    EXPECT_TRUE(rhi::validate_spirv_structure(std::vector<std::uint32_t>{rhi::k_spirv_magic, 0x10600U, 0U, 1U, 0U}).has_value());
}

TEST(SpirvValidate, ATruncatedInstructionIsRefusedWithItsPosition) {
    std::vector<std::uint32_t> words = tiny_module();
    words.pop_back(); // OpMemoryModel wants 3 words, 2 remain
    const auto r = rhi::validate_spirv_structure(words);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("truncated"), std::string::npos) << r.error().message;
    EXPECT_NE(r.error().message.find("word 7"), std::string::npos) << r.error().message;
    EXPECT_NE(r.error().message.find("opcode 14"), std::string::npos) << r.error().message;
}

TEST(SpirvValidate, AHeaderThatIsShortWrongOrEmptyIsRefused) {
    EXPECT_FALSE(rhi::validate_spirv_structure({}).has_value());
    EXPECT_FALSE(rhi::validate_spirv_structure(std::vector<std::uint32_t>{rhi::k_spirv_magic, 1U}).has_value());
    std::vector<std::uint32_t> words = tiny_module();
    words[0] = 0x03022307U; // byte-swapped magic
    const auto r = rhi::validate_spirv_structure(words);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("magic"), std::string::npos) << r.error().message;
    words = tiny_module();
    words[3] = 0; // an id bound of 0
    const auto bound = rhi::validate_spirv_structure(words);
    ASSERT_FALSE(bound.has_value());
    EXPECT_NE(bound.error().message.find("id bound is 0"), std::string::npos) << bound.error().message;
}

TEST(SpirvValidate, AZeroWordCountIsRefused) {
    std::vector<std::uint32_t> words = tiny_module();
    words[5] = op(17, 0);
    const auto r = rhi::validate_spirv_structure(words);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("word count of 0"), std::string::npos) << r.error().message;
}

TEST(SpirvValidate, ATruncatedFileIsRefusedAndNamed) {
    const fs::path dir = fs::temp_directory_path() / "quat_spirv_validate_test";
    fs::create_directories(dir);
    const std::vector<std::uint32_t> words = tiny_module();

    const fs::path good = dir / "good.spv";
    write_words(good, words, words.size());
    const auto loaded = rhi::read_spirv_file(good.string());
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_EQ(loaded->size(), words.size());

    // Cut mid-instruction at a whole word: the size check passes, the structure does not.
    const fs::path cut = dir / "cut.spv";
    write_words(cut, words, words.size() - 1);
    const auto r = rhi::read_spirv_file(cut.string());
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("truncated"), std::string::npos) << r.error().message;
    EXPECT_NE(r.error().message.find("cut.spv"), std::string::npos) << r.error().message;

    // Cut mid-word: not a whole number of words.
    const fs::path ragged = dir / "ragged.spv";
    {
        std::ofstream out(ragged, std::ios::binary);
        out.write(reinterpret_cast<const char*>(words.data()), 10);
    }
    const auto rr = rhi::read_spirv_file(ragged.string());
    ASSERT_FALSE(rr.has_value());
    EXPECT_NE(rr.error().message.find("ragged.spv"), std::string::npos) << rr.error().message;

    // A file with the wrong magic number names itself and says so.
    const fs::path bad_magic = dir / "bad_magic.spv";
    {
        std::vector<std::uint32_t> swapped = words;
        swapped[0] = 0x03022307U;
        write_words(bad_magic, swapped, swapped.size());
    }
    const auto rm = rhi::read_spirv_file(bad_magic.string());
    ASSERT_FALSE(rm.has_value());
    EXPECT_NE(rm.error().message.find("magic"), std::string::npos) << rm.error().message;
    EXPECT_NE(rm.error().message.find("bad_magic.spv"), std::string::npos) << rm.error().message;

    // Missing and empty files name themselves too.
    EXPECT_NE(rhi::read_spirv_file((dir / "absent.spv").string()).error().message.find("absent.spv"),
              std::string::npos);
    const fs::path empty = dir / "empty.spv";
    { std::ofstream out(empty, std::ios::binary); }
    const auto re = rhi::read_spirv_file(empty.string());
    ASSERT_FALSE(re.has_value());
    EXPECT_NE(re.error().message.find("empty.spv"), std::string::npos) << re.error().message;
    fs::remove_all(dir);
}

// Every module the build cooks is structurally sound (spirv-val checks the
// rest where ENGINE_VALIDATE_SHADERS is on).
TEST(SpirvValidate, EveryCookedShaderIsWellFormed) {
    const fs::path dir = QUAT_COOKED_SHADER_DIR;
    if (!fs::exists(dir)) GTEST_SKIP() << "no cooked shaders at " << dir;
    int checked = 0;
    for (const auto& entry : fs::recursive_directory_iterator(dir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".spv") continue;
        const auto words = rhi::read_spirv_file(entry.path().string());
        EXPECT_TRUE(words.has_value()) << (words ? "" : words.error().message);
        ++checked;
    }
    EXPECT_GT(checked, 0) << "no cooked shaders under " << dir;
}

} // namespace
