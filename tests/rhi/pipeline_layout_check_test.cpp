// Pipeline creation checks the set layouts against the shader (#435): the
// descriptors each entry point uses are read from the SPIR-V
// (spirv_entry_point_resources), and a set layout that misses one, gives it
// another descriptor type, a smaller array or the wrong stages fails
// GraphicsPipeline/ComputePipeline::create with an error naming the shader
// parameter, instead of reaching the GPU as undefined behaviour.

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/compute_pipeline.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/graphics_pipeline.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/rhi/shader_reflection.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"

namespace {

namespace fs = std::filesystem;
namespace rhi = engine::rhi;
using rhi::DescriptorBinding;
using rhi::EntryPointResources;

// ---------------------------------------------------------------------------
// A hand-assembled SPIR-V module (no slangc needed).
// ---------------------------------------------------------------------------

class SpirvBuilder {
public:
    explicit SpirvBuilder(std::uint32_t version) : words_{0x07230203U, version, 0U, 100U, 0U} {}

    void op(std::uint32_t opcode, std::vector<std::uint32_t> operands) {
        words_.push_back((static_cast<std::uint32_t>(operands.size() + 1) << 16U) | opcode);
        words_.insert(words_.end(), operands.begin(), operands.end());
    }
    // A literal string operand, NUL-terminated and padded to whole words.
    static std::vector<std::uint32_t> str(const std::string& s) {
        std::vector<std::uint32_t> out((s.size() + 4) / 4, 0U);
        for (std::size_t i = 0; i < s.size(); ++i) {
            out[i / 4] |= static_cast<std::uint32_t>(static_cast<unsigned char>(s[i]))
                          << (8U * (i % 4));
        }
        return out;
    }
    static std::vector<std::uint32_t> cat(std::vector<std::uint32_t> a,
                                          const std::vector<std::uint32_t>& b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    }
    [[nodiscard]] const std::vector<std::uint32_t>& words() const { return words_; }

private:
    std::vector<std::uint32_t> words_;
};

// Ids.
enum : std::uint32_t {
    kMain = 1, kFrag, kUint, kFloat, kRta, kSsboStruct, kPtrSsbo, kBuf,
    kImg, kFour, kImgArr, kPtrImgArr, kImgs, kSamplerT, kPtrSampler, kSmp,
    kCbStruct, kPtrCb, kCb, kSampledT, kPtrSampled, kTex, kBufAlias,
};

// A compute entry "main" using g_buf (SSBO, set 0 binding 3) and g_imgs
// (4 storage images, set 1 binding 0); a fragment entry "frag" using g_smp
// (sampler, set 0 binding 1) and g_tex (sampled image, set 0 binding 2);
// g_cb (uniform buffer, set 0 binding 7) is declared but used by neither.
// A second g_buf variable aliases the first (Slang declares one per element
// width a ByteAddressBuffer is read at): still one resource.
std::vector<std::uint32_t> test_module(std::uint32_t version) {
    SpirvBuilder b(version);
    b.op(15, SpirvBuilder::cat(SpirvBuilder::cat({5, kMain}, SpirvBuilder::str("main")),
                               {kBuf, kImgs, kBufAlias}));
    b.op(15, SpirvBuilder::cat(SpirvBuilder::cat({4, kFrag}, SpirvBuilder::str("frag")),
                               {kSmp, kTex}));
    b.op(5, SpirvBuilder::cat({kBuf}, SpirvBuilder::str("g_buf")));
    b.op(5, SpirvBuilder::cat({kImgs}, SpirvBuilder::str("g_imgs")));
    b.op(5, SpirvBuilder::cat({kSmp}, SpirvBuilder::str("g_smp")));
    b.op(5, SpirvBuilder::cat({kTex}, SpirvBuilder::str("g_tex")));
    b.op(5, SpirvBuilder::cat({kCb}, SpirvBuilder::str("g_cb")));
    b.op(5, SpirvBuilder::cat({kBufAlias}, SpirvBuilder::str("g_buf")));
    const auto decorate = [&](std::uint32_t id, std::uint32_t set, std::uint32_t binding) {
        b.op(71, {id, 34, set});
        b.op(71, {id, 33, binding});
    };
    decorate(kBuf, 0, 3);
    decorate(kImgs, 1, 0);
    decorate(kSmp, 0, 1);
    decorate(kTex, 0, 2);
    decorate(kCb, 0, 7);
    decorate(kBufAlias, 0, 3);
    b.op(71, {kSsboStruct, 2}); // Block
    b.op(71, {kCbStruct, 2});
    b.op(21, {kUint, 32, 0});
    b.op(22, {kFloat, 32});
    b.op(29, {kRta, kUint});
    b.op(30, {kSsboStruct, kRta});
    b.op(32, {kPtrSsbo, 12, kSsboStruct});
    b.op(59, {kPtrSsbo, kBuf, 12});
    b.op(59, {kPtrSsbo, kBufAlias, 12});
    b.op(25, {kImg, kFloat, 1, 0, 0, 0, 2, 2}); // 2D storage image, rgba16f
    b.op(43, {kUint, kFour, 4});
    b.op(28, {kImgArr, kImg, kFour});
    b.op(32, {kPtrImgArr, 0, kImgArr});
    b.op(59, {kPtrImgArr, kImgs, 0});
    b.op(26, {kSamplerT});
    b.op(32, {kPtrSampler, 0, kSamplerT});
    b.op(59, {kPtrSampler, kSmp, 0});
    b.op(30, {kCbStruct, kFloat});
    b.op(32, {kPtrCb, 2, kCbStruct});
    b.op(59, {kPtrCb, kCb, 2});
    b.op(25, {kSampledT, kFloat, 1, 0, 0, 0, 1, 0}); // 2D sampled image
    b.op(32, {kPtrSampled, 0, kSampledT});
    b.op(59, {kPtrSampled, kTex, 0});
    return b.words();
}

const EntryPointResources* entry_named(const std::vector<EntryPointResources>& entries,
                                       const std::string& name) {
    const auto it = std::find_if(entries.begin(), entries.end(),
                                 [&](const EntryPointResources& e) { return e.name == name; });
    return it == entries.end() ? nullptr : &*it;
}

std::set<std::string> names_of(const EntryPointResources& e) {
    std::set<std::string> out;
    for (const DescriptorBinding& r : e.resources) out.insert(r.name);
    return out;
}

TEST(SpirvEntryPointResources, ReportsWhatEachEntryPointUses) {
    auto entries = rhi::spirv_entry_point_resources(test_module(0x00010500U));
    ASSERT_OK(entries);
    ASSERT_EQ(entries->size(), 2U);

    const EntryPointResources* main = entry_named(*entries, "main");
    ASSERT_NE(main, nullptr);
    EXPECT_TRUE(main->exact);
    EXPECT_EQ(main->stage, VK_SHADER_STAGE_COMPUTE_BIT);
    ASSERT_EQ(main->resources.size(), 2U);
    const DescriptorBinding& buf = main->resources[0]; // sorted by (set, binding)
    EXPECT_EQ(buf.name, "g_buf");
    EXPECT_EQ(buf.set, 0U);
    EXPECT_EQ(buf.binding, 3U);
    EXPECT_EQ(buf.type, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    EXPECT_EQ(buf.count, 1U);
    const DescriptorBinding& imgs = main->resources[1];
    EXPECT_EQ(imgs.name, "g_imgs");
    EXPECT_EQ(imgs.set, 1U);
    EXPECT_EQ(imgs.binding, 0U);
    EXPECT_EQ(imgs.type, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
    EXPECT_EQ(imgs.count, 4U);

    const EntryPointResources* frag = entry_named(*entries, "frag");
    ASSERT_NE(frag, nullptr);
    EXPECT_EQ(frag->stage, VK_SHADER_STAGE_FRAGMENT_BIT);
    ASSERT_EQ(frag->resources.size(), 2U);
    EXPECT_EQ(frag->resources[0].name, "g_smp");
    EXPECT_EQ(frag->resources[0].type, VK_DESCRIPTOR_TYPE_SAMPLER);
    EXPECT_EQ(frag->resources[1].name, "g_tex");
    EXPECT_EQ(frag->resources[1].type, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE);
}

TEST(SpirvEntryPointResources, OlderModulesReportEveryDescriptorForEveryEntryPoint) {
    // Before SPIR-V 1.4 OpEntryPoint lists only Input/Output variables.
    auto entries = rhi::spirv_entry_point_resources(test_module(0x00010300U));
    ASSERT_OK(entries);
    const std::set<std::string> all{"g_buf", "g_imgs", "g_smp", "g_tex", "g_cb"};
    for (const EntryPointResources& e : *entries) {
        EXPECT_EQ(names_of(e), all) << e.name;
        EXPECT_FALSE(e.exact) << e.name;
    }
    const EntryPointResources* main = entry_named(*entries, "main");
    ASSERT_NE(main, nullptr);
    const auto cb = std::find_if(main->resources.begin(), main->resources.end(),
                                 [](const DescriptorBinding& r) { return r.name == "g_cb"; });
    ASSERT_NE(cb, main->resources.end());
    EXPECT_EQ(cb->type, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
}

TEST(SpirvEntryPointResources, RejectsMalformedModules) {
    EXPECT_FALSE(rhi::spirv_entry_point_resources({}).has_value());
    std::vector<std::uint32_t> words = test_module(0x00010500U);
    words[0] = 0xDEADBEEFU;
    EXPECT_FALSE(rhi::spirv_entry_point_resources(words).has_value());
    words = test_module(0x00010500U);
    words.resize(words.size() - 1); // the last instruction overruns the module
    const auto truncated = rhi::spirv_entry_point_resources(words);
    ASSERT_FALSE(truncated.has_value());
    EXPECT_NE(truncated.error().message.find("overruns"), std::string::npos);
}

// ---------------------------------------------------------------------------
// check_set_layouts
// ---------------------------------------------------------------------------

EntryPointResources compute_entry() {
    EntryPointResources e;
    e.name = "main";
    e.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    e.resources = {
        {0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, "g_params"},
        {0, 2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 3, VK_SHADER_STAGE_COMPUTE_BIT, "g_pages"},
    };
    return e;
}

std::vector<DescriptorBinding> matching_layout() {
    return {
        {0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, ""},
        {0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, ""}, // unused: fine
        {0, 2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 3, VK_SHADER_STAGE_ALL, ""},
    };
}

std::string check_error(const std::vector<DescriptorBinding>& set0,
                        const EntryPointResources& entry) {
    const std::array<std::span<const DescriptorBinding>, 1> sets{set0};
    const auto r = rhi::check_set_layouts(sets, entry);
    return r ? std::string() : r.error().message;
}

TEST(CheckSetLayouts, AcceptsALayoutThatCoversTheEntryPoint) {
    EXPECT_EQ(check_error(matching_layout(), compute_entry()), "");
}

TEST(CheckSetLayouts, NamesAMissingBinding) {
    std::vector<DescriptorBinding> layout = matching_layout();
    layout.erase(layout.begin() + 2);
    const std::string e = check_error(layout, compute_entry());
    EXPECT_NE(e.find("'g_pages' (set 0, binding 2"), std::string::npos) << e;
    EXPECT_NE(e.find("no binding 2"), std::string::npos) << e;
}

TEST(CheckSetLayouts, NamesADescriptorTypeMismatch) {
    std::vector<DescriptorBinding> layout = matching_layout();
    layout[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    const std::string e = check_error(layout, compute_entry());
    EXPECT_NE(e.find("'g_params'"), std::string::npos) << e;
    EXPECT_NE(e.find("declares a uniform buffer, the set layout a storage buffer"),
              std::string::npos)
        << e;
}

TEST(CheckSetLayouts, NamesAShortArray) {
    std::vector<DescriptorBinding> layout = matching_layout();
    layout[2].count = 2;
    const std::string e = check_error(layout, compute_entry());
    EXPECT_NE(e.find("3 array elements, the set layout 2"), std::string::npos) << e;
}

TEST(CheckSetLayouts, NamesAStageTheBindingIsNotVisibleTo) {
    std::vector<DescriptorBinding> layout = matching_layout();
    layout[0].stages = VK_SHADER_STAGE_FRAGMENT_BIT;
    const std::string e = check_error(layout, compute_entry());
    EXPECT_NE(e.find("not visible to the compute stage"), std::string::npos) << e;
}

TEST(CheckSetLayouts, NamesASetThePipelineLayoutLacks) {
    EntryPointResources entry = compute_entry();
    entry.resources[1].set = 1;
    const std::string e = check_error(matching_layout(), entry);
    EXPECT_NE(e.find("only 1 set layout"), std::string::npos) << e;
}

// A pre-1.4 module reports every declared descriptor for every entry point,
// so a binding missing from the layout or hidden from the stage may simply be
// unused by it: only what the layout holds is checked, for type and size.
TEST(CheckSetLayouts, InexactEntryPointsCheckOnlyWhatTheLayoutHolds) {
    EntryPointResources entry = compute_entry();
    entry.exact = false;
    entry.resources.push_back(
        {1, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, "g_elsewhere"});
    std::vector<DescriptorBinding> layout = matching_layout();
    layout.erase(layout.begin() + 2);                 // g_pages: maybe unused
    layout[0].stages = VK_SHADER_STAGE_FRAGMENT_BIT;  // g_params: maybe another stage's
    EXPECT_EQ(check_error(layout, entry), "");
    layout[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; // but never another type
    EXPECT_NE(check_error(layout, entry).find("'g_params'"), std::string::npos);
}

TEST(CheckSetLayouts, AcceptsDynamicBuffersAndRuntimeArrays) {
    EntryPointResources entry = compute_entry();
    entry.resources[1].count = 0; // runtime-sized
    std::vector<DescriptorBinding> layout = matching_layout();
    layout[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    layout[2].count = 64;
    EXPECT_EQ(check_error(layout, entry), "");
}

// ---------------------------------------------------------------------------
// Every cooked shader parses, and agrees with its JSON reflection.
// ---------------------------------------------------------------------------

std::vector<std::uint32_t> read_words(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::vector<std::uint32_t> words(bytes.size() / 4);
    std::copy_n(bytes.data(), words.size() * 4, reinterpret_cast<char*>(words.data()));
    return words;
}

std::string read_text(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

TEST(SpirvEntryPointResources, EveryCookedShaderAgreesWithItsReflection) {
    std::size_t checked = 0;
    for (const auto& file : fs::recursive_directory_iterator(QUAT_COOKED_SHADER_DIR)) {
        if (file.path().extension() != ".spv") continue;
        const std::string label = file.path().filename().generic_string();
        const std::vector<std::uint32_t> words = read_words(file.path());
        // The layout check is exact per entry point only from SPIR-V 1.4
        // (OpEntryPoint lists every global used); slangc must keep emitting it.
        ASSERT_GE(words.size(), 2U) << label;
        EXPECT_GE(words[1], 0x00010400U) << label << ": SPIR-V older than 1.4";
        auto entries = rhi::spirv_entry_point_resources(words);
        ASSERT_TRUE(entries.has_value()) << label << ": " << entries.error().message;
        fs::path json_path = file.path();
        json_path.replace_extension(".json");
        auto reflection = rhi::parse_reflection_json(read_text(json_path));
        ASSERT_TRUE(reflection.has_value()) << label;
        for (const EntryPointResources& e : *entries) {
            std::set<std::pair<std::uint32_t, std::uint32_t>> slots;
            for (const DescriptorBinding& r : e.resources) {
                // Same-typed aliases (a ByteAddressBuffer read at several
                // widths) are merged; two resources at one slot would need
                // two descriptor types there.
                EXPECT_TRUE(slots.insert({r.set, r.binding}).second)
                    << label << " " << e.name << ": two resources at set " << r.set
                    << " binding " << r.binding;
                // A top-level parameter is in the JSON under the same name;
                // its slot and type must agree (ParameterBlock members are
                // not, and are covered by the SPIR-V alone).
                if (const DescriptorBinding* j = reflection->find_binding(r.name)) {
                    EXPECT_EQ(j->set, r.set) << label << " " << r.name;
                    EXPECT_EQ(j->binding, r.binding) << label << " " << r.name;
                    EXPECT_EQ(j->type, r.type) << label << " " << r.name;
                }
            }
        }
        ++checked;
    }
    EXPECT_GT(checked, 50U) << "cooked shaders missing from " << QUAT_COOKED_SHADER_DIR;
}

// ---------------------------------------------------------------------------
// Pipeline creation refuses a mismatched layout (GPU).
// ---------------------------------------------------------------------------

// The skinning kernel's own resources as a set layout: what a correctly
// derived layout looks like.
std::vector<DescriptorBinding> layout_for(const rhi::LoadedShader& shader, const char* entry) {
    for (const EntryPointResources& e : shader.entry_resources) {
        if (e.name == entry) return e.resources;
    }
    return {};
}

TEST(GpuPipelineLayoutCheck, MismatchedComputeLayoutFailsCreation) {
    QUAT_REQUIRE_GPU(g);
    auto shader = g->cache.load(g->shader_dir + "/skinning.spv");
    ASSERT_OK(shader);
    const rhi::DescriptorBufferFunctions fns =
        rhi::DescriptorBufferFunctions::load(g->device.handle());
    const std::vector<DescriptorBinding> good = layout_for(**shader, "compute_main");
    ASSERT_GE(good.size(), 2U);

    // ComputePipeline does not derive push constants; give the kernel the
    // reflected range so only the set layout differs between the cases.
    std::uint32_t push = 0;
    for (const auto& pc : (*shader)->reflection.push_constant_ranges) {
        push = std::max(push, pc.offset + pc.size);
    }
    const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, push};
    const auto create_with_push = [&](const std::vector<DescriptorBinding>& bindings)
        -> std::expected<rhi::ComputePipeline, engine::core::Error> {
        auto layout = rhi::DescriptorSetLayout::create(g->device, fns, bindings);
        if (!layout) return std::unexpected(layout.error());
        const VkDescriptorSetLayout handle = layout->handle();
        rhi::ComputePipeline::CreateInfo info{};
        info.shader = *shader;
        info.set_layouts = {&handle, 1};
        if (push > 0) info.push_constants = {&range, 1};
        return rhi::ComputePipeline::create(g->device, g->cache.handle(), info);
    };
    EXPECT_OK(create_with_push(good));

    std::vector<DescriptorBinding> retyped = good;
    retyped[0].type = retyped[0].type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                          ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                          : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    auto r = create_with_push(retyped);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("'" + good[0].name + "'"), std::string::npos)
        << r.error().message;
    EXPECT_NE(r.error().message.find("skinning.spv"), std::string::npos) << r.error().message;

    std::vector<DescriptorBinding> shifted = good;
    shifted.back().binding += 16; // the slot moved in the C++ table only
    r = create_with_push(shifted);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("no binding"), std::string::npos) << r.error().message;

    std::vector<DescriptorBinding> hidden = good;
    hidden[0].stages = VK_SHADER_STAGE_FRAGMENT_BIT;
    r = create_with_push(hidden);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("compute stage"), std::string::npos) << r.error().message;
}

// The graphics path: grass.slang's vertex entry reads the blades and the
// wind field, its fragment entry only the params. A layout giving each
// binding the stages that use it creates; hiding a binding from the stage
// that reads it fails with that stage named.
TEST(GpuPipelineLayoutCheck, GraphicsStagesAreCheckedPerEntryPoint) {
    QUAT_REQUIRE_GPU(g);
    auto shader = g->cache.load(g->shader_dir + "/grass.spv");
    ASSERT_OK(shader);
    const rhi::DescriptorBufferFunctions fns =
        rhi::DescriptorBufferFunctions::load(g->device.handle());
    // The union of both entry points' resources, each visible to its users.
    std::vector<DescriptorBinding> layout;
    for (const char* entry : {"vertex_main", "fragment_main"}) {
        for (const DescriptorBinding& r : layout_for(**shader, entry)) {
            const auto it = std::find_if(layout.begin(), layout.end(), [&](const auto& b) {
                return b.binding == r.binding;
            });
            if (it == layout.end()) {
                layout.push_back(r);
            } else {
                it->stages |= r.stages;
            }
        }
    }
    const auto fragment_only = std::find_if(layout.begin(), layout.end(), [](const auto& b) {
        return b.stages == VK_SHADER_STAGE_FRAGMENT_BIT;
    });
    EXPECT_EQ(fragment_only, layout.end()) << "grass.slang's fragment reads only shared params";
    const auto vertex_only = std::find_if(layout.begin(), layout.end(), [](const auto& b) {
        return b.stages == VK_SHADER_STAGE_VERTEX_BIT;
    });
    ASSERT_NE(vertex_only, layout.end()) << "grass.slang's vertex reads the blades alone";
    const auto shared = std::find_if(layout.begin(), layout.end(), [](const auto& b) {
        return b.stages == (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
    });
    ASSERT_NE(shared, layout.end()) << "grass.slang's params are read by both stages";

    std::uint32_t push = 0;
    for (const auto& pc : (*shader)->reflection.push_constant_ranges) {
        push = std::max(push, pc.offset + pc.size);
    }
    const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                    push};
    const auto create = [&](const std::vector<DescriptorBinding>& bindings)
        -> std::expected<rhi::GraphicsPipeline, engine::core::Error> {
        auto set = rhi::DescriptorSetLayout::create(g->device, fns, bindings);
        if (!set) return std::unexpected(set.error());
        const VkDescriptorSetLayout handle = set->handle();
        rhi::GraphicsPipeline::CreateInfo info{};
        info.vertex = *shader;
        info.fragment = *shader;
        info.color_formats = engine::renderer::gbuffer_color_formats;
        info.depth_format = engine::renderer::gbuffer_depth_format;
        info.set_layouts = {&handle, 1};
        if (push > 0) info.push_constants = {&range, 1};
        return rhi::GraphicsPipeline::create(g->device, g->cache.handle(), info);
    };
    EXPECT_OK(create(layout));

    std::vector<DescriptorBinding> hidden = layout;
    hidden[static_cast<std::size_t>(vertex_only - layout.begin())].stages =
        VK_SHADER_STAGE_FRAGMENT_BIT;
    auto r = create(hidden);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("'" + vertex_only->name + "'"), std::string::npos)
        << r.error().message;
    EXPECT_NE(r.error().message.find("vertex stage"), std::string::npos) << r.error().message;

    hidden = layout;
    hidden[static_cast<std::size_t>(shared - layout.begin())].stages = VK_SHADER_STAGE_VERTEX_BIT;
    r = create(hidden);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("fragment stage"), std::string::npos) << r.error().message;
}

TEST(GpuPipelineLayoutCheck, MissingEntryPointIsNamed) {
    QUAT_REQUIRE_GPU(g);
    auto shader = g->cache.load(g->shader_dir + "/skinning.spv");
    ASSERT_OK(shader);
    rhi::ComputePipeline::CreateInfo info{};
    info.shader = *shader;
    info.entry = "no_such_entry";
    const auto r = rhi::ComputePipeline::create(g->device, g->cache.handle(), info);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("no entry point 'no_such_entry'"), std::string::npos)
        << r.error().message;
}

} // namespace
