// Cooked shaders declare only SPIR-V capabilities the engine's device supports
// as created (#136 review).
//
// spirv-val (ENGINE_VALIDATE_SHADERS) checks a module against the Vulkan 1.3
// environment, not against the features the device was created with, and
// lavapipe / MoltenVK accept such modules anyway. The validation layer does
// not: a module declaring a capability whose feature is off fails
// VkShaderModuleCreateInfo validation for every pipeline built from it. So the
// allow-list below mirrors src/rhi/device.cpp; a new capability needs its
// feature enabled there (and a fallback where it is optional) first.
//
// Not allowed, DrawParameters (shaderDrawParameters is not enabled): Slang
// lowers SV_InstanceID to InstanceIndex - BaseInstance and, since 2025.12,
// SV_VertexID to VertexIndex - BaseVertex (D3D semantics). Shaders read the
// Vulkan builtins through instance_index() / vertex_index()
// (assets/shaders/lib/instancing.slang) instead.

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support/cooked_spirv.hpp"

namespace {

using quat_test::k_spirv_magic;

constexpr std::uint32_t k_op_capability = 17;
constexpr std::uint32_t k_draw_parameters = 4427;

struct Allowed {
    std::uint32_t capability;
    const char*   why; // the device feature that covers it, or "core"
};

// Capabilities the device as created in src/rhi/device.cpp accepts.
constexpr Allowed k_allowed[] = {
    {1, "Shader: core"},
    {49, "StorageImageExtendedFormats: shaderStorageImageExtendedFormats when offered; "
         "pipelines needing it are refused without it"},
    {50, "ImageQuery: core"},
    {5347, "PhysicalStorageBufferAddresses: bufferDeviceAddress (required)"},
    // R27.2 CDLOD terrain: NonUniformResourceIndex into the height-page array.
    // The capability is core in 1.2; indexing sampled-image arrays with it
    // needs shaderSampledImageArrayNonUniformIndexing, enabled when offered
    // (TerrainCdlod::create refuses a device without it).
    {5301, "ShaderNonUniform: core; shaderSampledImageArrayNonUniformIndexing when offered"},
    {5379, "DemoteToHelperInvocation: shaderDemoteToHelperInvocation (required by Vulkan 1.3; "
           "every discard demotes, lib/demote.slang)"},
};

// The OpCapability operands of a module; empty for a malformed one.
[[nodiscard]] std::vector<std::uint32_t> capabilities(const std::vector<std::uint32_t>& words) {
    if (words.size() < 5 || words[0] != k_spirv_magic) return {};
    std::vector<std::uint32_t> caps;
    for (std::size_t i = 5; i < words.size();) {
        const std::uint32_t count = words[i] >> 16U;
        if (count == 0 || i + count > words.size()) return {};
        if ((words[i] & 0xFFFFU) == k_op_capability && count >= 2) caps.push_back(words[i + 1]);
        i += count;
    }
    return caps;
}

// The declared capabilities that are not on the allow-list.
[[nodiscard]] std::vector<std::uint32_t> unsupported(const std::vector<std::uint32_t>& words) {
    std::vector<std::uint32_t> bad;
    for (const std::uint32_t cap : capabilities(words)) {
        bool ok = false;
        for (const Allowed& a : k_allowed) ok = ok || a.capability == cap;
        if (!ok) bad.push_back(cap);
    }
    return bad;
}

[[nodiscard]] std::string describe(std::uint32_t cap) {
    if (cap == k_draw_parameters) {
        return "DrawParameters (4427): needs shaderDrawParameters, which the device does not "
               "enable; read VertexIndex / InstanceIndex through vertex_index() / "
               "instance_index() (lib/instancing.slang) instead of SV_VertexID / SV_InstanceID";
    }
    return "capability " + std::to_string(cap) +
           ": enable its device feature in src/rhi/device.cpp, then allow it here";
}

[[nodiscard]] std::vector<std::uint32_t> module_with(std::initializer_list<std::uint32_t> caps) {
    std::vector<std::uint32_t> words{k_spirv_magic, 0x00010600U, 0U, 1U, 0U};
    for (const std::uint32_t cap : caps) {
        words.push_back((2U << 16U) | k_op_capability);
        words.push_back(cap);
    }
    return words;
}

TEST(SpirvCapability, FlagsDrawParameters) {
    EXPECT_EQ(unsupported(module_with({1, k_draw_parameters})),
              std::vector<std::uint32_t>{k_draw_parameters});
}

TEST(SpirvCapability, FlagsCapabilitiesOffTheAllowList) {
    EXPECT_EQ(unsupported(module_with({1, 11 /* Int64: shaderInt64 not enabled */})),
              std::vector<std::uint32_t>{11});
}

TEST(SpirvCapability, AcceptsCapabilitiesTheDeviceEnables) {
    EXPECT_TRUE(unsupported(module_with({1, 49, 50, 5347, 5379})).empty());
}

TEST(SpirvCapability, MalformedModulesYieldNothing) {
    std::vector<std::uint32_t> bad_magic = module_with({k_draw_parameters});
    bad_magic[0] = 0;
    EXPECT_TRUE(unsupported(bad_magic).empty());
    std::vector<std::uint32_t> truncated = module_with({k_draw_parameters});
    truncated.pop_back();
    EXPECT_TRUE(unsupported(truncated).empty());
}

// OpKill (Slang's `discard`) ends the invocation, leaving its quad's later
// derivatives undefined; engine shaders discard through demote_fragment()
// (assets/shaders/lib/demote.slang), which keeps it alive as a helper.
// OpTerminateInvocation has the same problem.
[[nodiscard]] bool has_op(const std::vector<std::uint32_t>& words, std::uint32_t opcode) {
    if (words.size() < 5 || words[0] != k_spirv_magic) return false;
    for (std::size_t i = 5; i < words.size();) {
        const std::uint32_t count = words[i] >> 16U;
        if (count == 0 || i + count > words.size()) return false;
        if ((words[i] & 0xFFFFU) == opcode) return true;
        i += count;
    }
    return false;
}

constexpr std::uint32_t k_op_kill = 252;
constexpr std::uint32_t k_op_terminate_invocation = 4416;

TEST(SpirvCapability, NoCookedShaderEndsAnInvocationOnDiscard) {
    const auto modules = quat_test::load_cooked_spirv(QUAT_COOKED_SHADER_DIR);
    if (modules.empty()) GTEST_SKIP() << "no cooked shaders at " << QUAT_COOKED_SHADER_DIR;
    for (const auto& module : modules) {
        EXPECT_FALSE(has_op(module.words, k_op_kill))
            << module.path.filename() << " uses OpKill: discard with demote_fragment() "
            << "(lib/demote.slang) so the quad's derivatives stay defined";
        EXPECT_FALSE(has_op(module.words, k_op_terminate_invocation))
            << module.path.filename() << " uses OpTerminateInvocation: use demote_fragment()";
    }
}

TEST(SpirvCapability, NoCookedShaderNeedsAFeatureTheDeviceLacks) {
    const auto modules = quat_test::load_cooked_spirv(QUAT_COOKED_SHADER_DIR);
    if (modules.empty()) GTEST_SKIP() << "no cooked shaders at " << QUAT_COOKED_SHADER_DIR;
    for (const auto& module : modules) {
        ASSERT_FALSE(module.words.empty()) << module.path << " is not whole SPIR-V words";
        for (const std::uint32_t cap : unsupported(module.words)) {
            ADD_FAILURE() << module.path.filename() << " declares " << describe(cap);
        }
    }
}

} // namespace
