// The push-constant blocks of the cooked shaders have exactly the layout of
// their C++ mirrors (GBufferPushConstants in mesh_pass.hpp,
// ShadowMaterialPushConstants in shadow_pass.hpp). The C++ side pins its
// sizes and offsets with static_asserts; this pins the Slang side to the same
// numbers through the cooked reflection JSON. A field added to one side only
// (the #150 / #167 merge left a pad word in shadow_material.slang: a 68-byte
// block under a 64-byte pipeline range) fails here, not just under the
// validation layer.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/push_constants.hpp"

namespace {

namespace fs = std::filesystem;
namespace r = engine::renderer;
using json = nlohmann::json;

struct Field {
    std::string   name;
    std::uint32_t offset = 0;
};

struct Block {
    std::uint32_t      size = 0;
    std::vector<Field> fields;
};

std::optional<std::uint32_t> uint_at(const json& j, const char* key) {
    if (!j.is_object() || !j.contains(key) || !j[key].is_number_unsigned()) return std::nullopt;
    return j[key].get<std::uint32_t>();
}

// The push-constant block `pc` of the cooked shader `name`, from its
// reflection JSON; nullopt when the file or the block is missing.
std::optional<Block> push_block(const std::string& name) {
    std::ifstream in(fs::path(QUAT_COOKED_SHADER_DIR) / (name + ".json"));
    if (!in) return std::nullopt;
    const json doc = json::parse(in, nullptr, false);
    if (doc.is_discarded() || !doc.contains("parameters") || !doc["parameters"].is_array()) {
        return std::nullopt;
    }
    for (const json& p : doc["parameters"]) {
        if (!p.is_object() || !p.contains("name") || p["name"] != std::string("pc")) continue;
        if (!p.contains("type") || !p["type"].contains("elementVarLayout")) return std::nullopt;
        const json& layout = p["type"]["elementVarLayout"];
        Block b;
        const auto size = layout.contains("binding") ? uint_at(layout["binding"], "size") : std::nullopt;
        if (!size) return std::nullopt;
        b.size = *size;
        if (!layout.contains("type") || !layout["type"].contains("fields")) return std::nullopt;
        for (const json& f : layout["type"]["fields"]) {
            if (!f.contains("name") || !f["name"].is_string() || !f.contains("binding")) continue;
            const auto offset = uint_at(f["binding"], "offset");
            if (offset) b.fields.push_back({f["name"].get<std::string>(), *offset});
        }
        return b;
    }
    return std::nullopt;
}

std::optional<std::uint32_t> offset_of(const Block& b, const std::string& name) {
    for (const Field& f : b.fields) {
        if (f.name == name) return f.offset;
    }
    return std::nullopt;
}

void expect_layout(const std::string& shader, std::size_t size,
                   const std::vector<std::pair<std::string, std::size_t>>& offsets) {
    const auto block = push_block(shader);
    ASSERT_TRUE(block.has_value()) << shader << ": no push-constant block in the reflection";
    EXPECT_EQ(block->size, size) << shader;
    EXPECT_LE(block->size, engine::rhi::required_push_constant_bytes) << shader;
    for (const auto& [name, offset] : offsets) {
        const auto got = offset_of(*block, name);
        ASSERT_TRUE(got.has_value()) << shader << ": no field " << name;
        EXPECT_EQ(*got, offset) << shader << "." << name;
    }
}

} // namespace

TEST(PushConstantLayout, GBufferMatchesItsCppMirror) {
    using P = r::GBufferPushConstants;
    expect_layout("gbuffer", sizeof(P),
                  {{"instances", offsetof(P, instances)},
                   {"visible", offsetof(P, visible)},
                   {"time", offsetof(P, time)},
                   {"season_phase", offsetof(P, season_phase)},
                   {"prev_positions", offsetof(P, prev_positions)},
                   {"frame", offsetof(P, frame)},
                   {"alpha_hash", offsetof(P, alpha_hash)},
                   {"camera", offsetof(P, camera)}});
}

TEST(PushConstantLayout, ShadowMaterialMatchesItsCppMirror) {
    using P = r::ShadowMaterialPushConstants;
    expect_layout("shadow_material", sizeof(P),
                  {{"to_light", offsetof(P, to_light)},
                   {"cascade", offsetof(P, cascade)},
                   {"alpha_hash", offsetof(P, alpha_hash)},
                   {"season_phase", offsetof(P, season_phase)},
                   {"frame", offsetof(P, frame)}});
}
