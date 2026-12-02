// load_scene's per-entity rules for glTF references (#363), on the CPU: a
// mesh.gltf / model_node.gltf that leaves the project, or names a glTF that
// fails to load, costs only the entities referencing it (that mesh / model
// node), with one warning per field naming the entity and the field; every
// other reference and entity is kept.

#include <filesystem>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/core/utf8_path.hpp"
#include "scene/scene_io_refs.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
namespace d = engine::scene::scene_io_detail;
using nlohmann::json;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

std::size_t count_containing(const std::vector<std::string>& lines, const std::string& needle) {
    std::size_t n = 0;
    for (const std::string& l : lines) n += contains(l, needle) ? 1U : 0U;
    return n;
}

json entity(const std::string& name, const std::string& mesh_gltf, const std::string& node_gltf) {
    json e = {{"name", name}};
    if (!mesh_gltf.empty()) {
        e["mesh"] = {{"gltf", mesh_gltf}, {"mesh_key", mesh_gltf + "#mesh0.prim0"}};
    }
    if (!node_gltf.empty()) e["model_node"] = {{"gltf", node_gltf}, {"node", 0}};
    return e;
}

TEST(SceneIoRefs, EscapingReferencesCostOnlyTheirEntityAndField) {
    quat::test::TempProject project("quat_scene_refs");
    const std::string inside = "assets/models/crate.gltf";
    const std::string abs_inside = engine::core::path_to_generic_utf8(project.path() / inside);
    const json doc = {{"entities",
                       json::array({entity("Good", inside, inside),
                                    entity("AbsInside", abs_inside, ""),
                                    entity("Climbs", "../outside.gltf", inside),
                                    entity("Absolute", "/elsewhere/x.gltf", "/elsewhere/x.gltf"),
                                    entity("Plain", "", "")})}};
    auto entities = d::read_entities(doc);
    ASSERT_OK(entities);
    std::vector<std::string> warnings;
    const fs::path file = project.path() / "scene.json";
    const auto files = d::confine_gltf_references(*entities, project.path(), file, &warnings);

    // The confined files, by written path.
    ASSERT_EQ(files.size(), 2U);
    EXPECT_EQ(files.at(inside), project.path() / "assets" / "models" / "crate.gltf");
    EXPECT_EQ(files.at(abs_inside), project.path() / "assets" / "models" / "crate.gltf");

    const auto& e = *entities;
    ASSERT_EQ(e.size(), 5U);
    EXPECT_TRUE(e[0].mesh && e[0].model);
    EXPECT_TRUE(e[1].mesh);
    EXPECT_FALSE(e[2].mesh) << "the escaping mesh is dropped";
    EXPECT_TRUE(e[2].model) << "the entity's other, valid reference stays";
    EXPECT_FALSE(e[3].mesh || e[3].model);
    EXPECT_EQ(e[4].name, "Plain");

    // One warning per refused field, naming the entity and the field.
    ASSERT_EQ(warnings.size(), 3U);
    EXPECT_EQ(count_containing(warnings, "entities[2] 'Climbs' mesh.gltf: '../outside.gltf'"), 1U);
    EXPECT_EQ(count_containing(warnings, "entities[3] 'Absolute' mesh.gltf"), 1U);
    EXPECT_EQ(count_containing(warnings, "entities[3] 'Absolute' model_node.gltf"), 1U);
    EXPECT_EQ(count_containing(warnings, "escapes the project root"), 1U);
    EXPECT_EQ(count_containing(warnings, "outside the project root"), 2U);
    EXPECT_EQ(count_containing(warnings, "the entity loads without its"), 3U);
    for (const std::string& w : warnings) EXPECT_TRUE(contains(w, "scene.json")) << w;
}

TEST(SceneIoRefs, AGltfThatFailsToLoadCostsOnlyItsUsers) {
    const json doc = {{"entities", json::array({entity("A", "bad.gltf", "bad.gltf"),
                                                entity("B", "good.gltf", "bad.gltf"),
                                                entity("C", "good.gltf", "good.gltf")})}};
    auto entities = d::read_entities(doc);
    ASSERT_OK(entities);
    std::vector<std::string> warnings;
    d::drop_gltf_references(*entities, "bad.gltf",
                            "glTF buffers[0] uri '../../x.bin': the path escapes the project root",
                            "scene.json", &warnings);
    const auto& e = *entities;
    EXPECT_FALSE(e[0].mesh || e[0].model);
    EXPECT_TRUE(e[1].mesh);
    EXPECT_FALSE(e[1].model);
    EXPECT_TRUE(e[2].mesh && e[2].model);
    ASSERT_EQ(warnings.size(), 3U);
    EXPECT_EQ(count_containing(warnings, "glTF buffers[0] uri '../../x.bin'"), 3U);
    EXPECT_EQ(count_containing(warnings, "entities[1] 'B' model_node.gltf: 'bad.gltf'"), 1U);
}

TEST(SceneIoRefs, EntityLabelsAndKeys) {
    d::FileEntity named;
    named.name = "Crate";
    EXPECT_EQ(d::entity_label(3, named), "entities[3] 'Crate'");
    EXPECT_EQ(d::entity_label(0, d::FileEntity{}), "entities[0]");
    EXPECT_EQ(d::gltf_key("assets/models/crate.gltf"), "assets/models/crate.gltf");
}

} // namespace
