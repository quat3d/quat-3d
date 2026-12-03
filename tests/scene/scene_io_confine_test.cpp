// Asset paths inside a loaded scene file stay in the project (#363): scene
// files are untrusted (imported packs, downloads, files models write), so a
// mesh.gltf or model_node.gltf that leaves the project root — `..`, an
// absolute path elsewhere, or a symlink pointing out — is refused for its
// entity, with a warning naming the entity and the field, while the rest of
// the scene loads. Project-relative paths and absolute paths inside the
// project still load.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include <entt/entity/registry.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/gltf_loader.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_io.hpp"
#include "gltf_test_model.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace fs = std::filesystem;
namespace m = quat::test::gltf_model;
namespace s = engine::scene;
using nlohmann::json;

constexpr const char* k_model = "assets/models/character.gltf";

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

// `text` with its leading k_model replaced by `to` (keys are "<gltf>#...").
void retarget(json& value, const std::string& to) {
    if (!value.is_string()) return;
    const std::string text = value.get<std::string>();
    if (text.starts_with(k_model)) value = to + text.substr(std::string(k_model).size());
}

// Copies of `entities` (one saved model) whose glTF references name `to`,
// their names suffixed with `tag` and parents offset to the copy's indices.
void append_variant(json& out, const json& entities, const std::string& to,
                    const std::string& tag) {
    const auto base = static_cast<int>(out.size());
    for (json e : entities) {
        e["name"] = e.value("name", std::string()) + "@" + tag;
        if (const int parent = e.value("parent", -1); parent >= 0) e["parent"] = parent + base;
        if (e.contains("mesh")) {
            for (const char* key : {"gltf", "mesh_key", "material_key"}) retarget(e["mesh"][key], to);
        }
        if (e.contains("model_node")) retarget(e["model_node"]["gltf"], to);
        out.push_back(std::move(e));
    }
}

struct Counts {
    std::size_t entities = 0;
    std::size_t meshes = 0; // MeshSource with a loaded MeshRenderer
    std::size_t nodes = 0;  // ModelNode
};

Counts counts_for(s::Scene& scene, const std::string& tag) {
    Counts c;
    auto& r = scene.registry();
    for (auto [e, name] : r.view<s::Name>().each()) {
        if (!name.value.ends_with("@" + tag)) continue;
        ++c.entities;
        const auto* mr = r.try_get<s::MeshRenderer>(e);
        if (r.all_of<s::MeshSource>(e) && mr != nullptr && mr->mesh.is_loaded()) ++c.meshes;
        if (r.all_of<s::ModelNode>(e)) ++c.nodes;
    }
    return c;
}

TEST(GpuSceneIoConfine, AssetPathsOutsideTheProjectAreRefusedPerEntity) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("scene-confine");
    quat::test::TempDir outside("scene-confine-out");
    const std::string text = m::build(m::character()).text;
    fs::create_directories(project.path() / "assets" / "models");
    std::ofstream(project.path() / k_model) << text;
    std::ofstream(outside.path() / "character.gltf") << text;

    // The model as a scene file saves it: entities with mesh and model_node
    // references keyed by the project-relative path.
    engine::asset::AssetManager assets;
    s::Scene source;
    ASSERT_OK(s::GltfLoader::instantiate(project.path() / k_model, k_model, project.path(),
                                         g->allocator, g->transfer, assets, source));
    const fs::path saved = project.path() / "saved.json";
    ASSERT_OK(s::save_scene(source, saved));
    json doc;
    {
        std::ifstream in(saved);
        doc = json::parse(in, nullptr, false);
    }
    ASSERT_TRUE(doc.is_object() && doc["entities"].is_array());
    const json model = doc["entities"];
    std::size_t with_mesh = 0;
    std::size_t with_node = 0;
    for (const json& e : model) {
        with_mesh += e.contains("mesh") ? 1U : 0U;
        with_node += e.contains("model_node") ? 1U : 0U;
    }
    ASSERT_GT(with_mesh, 0U);
    ASSERT_GT(with_node, 0U);

    const std::string out_file = engine::core::path_to_generic_utf8(outside.path() / "character.gltf");
    json entities = json::array();
    append_variant(entities, model, k_model, "relative");
    append_variant(entities, model,
                   engine::core::path_to_generic_utf8(project.path() / k_model), "absolute_inside");
    append_variant(entities, model,
                   "../" + engine::core::path_to_generic_utf8(outside.path().filename()) +
                       "/character.gltf",
                   "dotdot");
    append_variant(entities, model, out_file, "absolute_outside");
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "assets" / "link", ec);
    const bool symlinks = !ec;
    if (symlinks) append_variant(entities, model, "assets/link/character.gltf", "symlink");
    doc["entities"] = entities;
    const fs::path file = project.path() / "scene.json";
    std::ofstream(file) << doc.dump(2);

    s::Scene scene;
    std::vector<std::string> warnings;
    ASSERT_OK(s::load_scene(scene, file, g->allocator, g->transfer, assets,
                            {.project_root = project.path(), .warnings = &warnings}));

    for (const char* tag : {"relative", "absolute_inside"}) {
        const Counts c = counts_for(scene, tag);
        EXPECT_EQ(c.entities, model.size()) << tag;
        EXPECT_EQ(c.meshes, with_mesh) << tag;
        EXPECT_EQ(c.nodes, with_node) << tag;
    }
    std::vector<std::string> refused = {"dotdot", "absolute_outside"};
    if (symlinks) refused.emplace_back("symlink");
    for (const std::string& tag : refused) {
        const Counts c = counts_for(scene, tag);
        EXPECT_EQ(c.entities, model.size()) << tag << ": the entities still load";
        EXPECT_EQ(c.meshes, 0U) << tag;
        EXPECT_EQ(c.nodes, 0U) << tag;
        std::size_t mesh_warnings = 0;
        std::size_t node_warnings = 0;
        for (const std::string& w : warnings) {
            if (!contains(w, "@" + tag + "'")) continue;
            EXPECT_TRUE(contains(w, "entities[")) << w;
            mesh_warnings += contains(w, " mesh.gltf: ") ? 1U : 0U;
            node_warnings += contains(w, " model_node.gltf: ") ? 1U : 0U;
        }
        EXPECT_EQ(mesh_warnings, with_mesh) << tag;
        EXPECT_EQ(node_warnings, with_node) << tag;
    }
    const std::size_t bad = refused.size() * (with_mesh + with_node);
    EXPECT_EQ(warnings.size(), bad);
    for (const std::string& w : warnings) {
        EXPECT_TRUE(contains(w, "escapes the project root") || contains(w, "outside the project root"))
            << w;
    }
}

// A glTF inside the project whose own buffer URI escapes it fails to load:
// only the entities using it lose their mesh, and the scene still loads.
TEST(GpuSceneIoConfine, AGltfWhoseOwnFilesEscapeCostsOnlyItsEntities) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("scene-confine-inner");
    fs::create_directories(project.path() / "assets" / "models");
    std::ofstream(project.path() / "assets" / "models" / "bad.gltf")
        << R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":4,"uri":"../../../outside.bin"}],)"
        << R"("meshes":[],"nodes":[{"name":"N"}],"scenes":[{"nodes":[0]}],"scene":0})";
    const fs::path file = project.path() / "scene.json";
    std::ofstream(file) << R"({"entities": [
        {"name": "Bad", "mesh": {"gltf": "assets/models/bad.gltf", "mesh_key": "assets/models/bad.gltf#mesh0.prim0"},
         "model_node": {"gltf": "assets/models/bad.gltf", "node": 0}},
        {"name": "Keep", "transform": {"position": [1, 2, 3]}}]})";
    engine::asset::AssetManager assets;
    s::Scene scene;
    std::vector<std::string> warnings;
    ASSERT_OK(s::load_scene(scene, file, g->allocator, g->transfer, assets,
                            {.project_root = project.path(), .warnings = &warnings}));
    auto& r = scene.registry();
    std::size_t names = 0;
    for (auto [e, n] : r.view<s::Name>().each()) {
        ++names;
        EXPECT_FALSE(r.all_of<s::MeshSource>(e)) << n.value;
        EXPECT_FALSE(r.all_of<s::ModelNode>(e)) << n.value;
    }
    EXPECT_EQ(names, 2U) << "both entities load";
    ASSERT_EQ(warnings.size(), 2U);
    for (const std::string& w : warnings) {
        EXPECT_TRUE(contains(w, "entities[0] 'Bad'")) << w;
        EXPECT_TRUE(contains(w, "glTF buffers[0] uri '../../../outside.bin'")) << w;
    }
}

TEST(GpuSceneIoConfine, AProjectRootIsRequired) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("scene-confine-root");
    const fs::path file = project.path() / "scene.json";
    std::ofstream(file) << R"({"entities": []})";
    engine::asset::AssetManager assets;
    s::Scene scene;
    EXPECT_ERR(s::load_scene(scene, file, g->allocator, g->transfer, assets, {}));
}

// #385 / review of #432: a scene file spelled inside the project whose
// folder was swapped for a link out before the load is refused, not read
// by path. (Resolving the path would report "outside" and used to fall back
// to opening it.)
TEST(GpuSceneIoConfine, ASceneFolderLinkedOutIsNotRead) {
    QUAT_REQUIRE_GPU(g);
    quat::test::TempDir project("scene-confine-swap");
    quat::test::TempDir outside("scene-confine-swap-out");
    std::ofstream(outside.path() / "level.json") << R"({"entities": [{"name": "Outside"}]})";
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), project.path() / "scenes", ec);
    if (ec) GTEST_SKIP() << "no directory symlinks here: " << ec.message();
    engine::asset::AssetManager assets;
    s::Scene scene;
    EXPECT_ERR(s::load_scene(scene, project.path() / "scenes" / "level.json", g->allocator, g->transfer,
                             assets, {.project_root = project.path()}));
    EXPECT_TRUE(scene.registry().view<entt::entity>().empty()) << "read the outside scene";
}

} // namespace
