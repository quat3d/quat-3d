// quat-pack and imports licensed for use only (#338): a bought FBX pack,
// imported under a declared commercial licence (provenance.json says
// "redistributable": false), never ships its source files (FBX, TGA, its
// records), even from a content root, and ships its models only cooked.
// Textures and audio the game uses directly ship in their runtime format.

#include <algorithm>
#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "engine/pack/dependencies.hpp"
#include "engine/pack/import_licence.hpp"
#include "engine/pack/stage.hpp"
#include "engine/project/game_project.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
namespace project = engine::project;

constexpr const char* k_army = "assets/imported/local/modern-army";

// A GLB holding only the JSON chunk `json`.
std::string glb(std::string json) {
    while (json.size() % 4 != 0) json += ' ';
    const auto u32 = [](std::uint32_t v) {
        std::string b(4, '\0');
        for (int i = 0; i < 4; ++i) b[static_cast<std::size_t>(i)] = static_cast<char>((v >> (8 * i)) & 0xFF);
        return b;
    };
    const auto len = static_cast<std::uint32_t>(json.size());
    return "glTF" + u32(2) + u32(12 + 8 + len) + u32(len) + "JSON" + json;
}

class CommercialImport : public ::testing::Test {
protected:
    quat::test::TempProject game{"quat_pack_commercial"};
    quat::test::TempProject out{"quat_pack_commercial_out"};

    void SetUp() override {
        // The whole assets/ tree is a content root, as many games set it.
        game.write("game.json", quat::test::game_json("assets/scenes/main.json", R"("content": ["assets"])"));
        game.write("assets/scenes/main.json", R"({"entities": [
            {"name": "Soldier", "mesh": {"gltf": "assets/imported/local/modern-army/FBX/Soldier.glb"}},
            {"name": "Tree", "mesh": {"gltf": "assets/imported/kenney/nature/tree.gltf"}}]})");
        game.write("assets/imported/local/modern-army/UI/badge.png", "png");
        const std::string army = k_army;
        game.write(army + "/provenance.json",
                   R"({"license": "LicenseRef-Commercial", "license_name": "Fab Standard License",
                       "redistributable": false, "files": []})");
        game.write(army + "/LICENSE.md", "# Modern Army\nNot redistributable.");
        game.write(army + "/.gitignore", "*\n");
        game.write(army + "/FBX/Soldier.fbx", "Kaydara FBX Binary  ");
        game.write(army + "/FBX/Soldier.glb", glb(R"({"asset":{"version":"2.0"},"images":[{"uri":"../Textures/soldier_d.png"}]})"));
        game.write(army + "/Textures/soldier_d.tga", "tga");
        game.write(army + "/Textures/soldier_d.png", "png");
        game.write(army + "/Audio/reload.wav", "RIFF");
        game.write(army + "/Readme.txt", "thanks for buying");
        // An open-licence import beside it ships as it always did.
        game.write("assets/imported/kenney/nature/provenance.json", R"({"license": "CC0-1.0"})");
        game.write("assets/imported/kenney/nature/tree.gltf", R"({"buffers": [{"uri": "tree.bin"}]})");
        game.write("assets/imported/kenney/nature/tree.bin", "bin");
        game.write("assets/imported/kenney/nature/LICENSE.md", "CC0");
        out.write("shaders/mesh.spv", "spv");
    }

    engine::pack::GameFiles collect() {
        auto p = project::load_game_project(game.path());
        EXPECT_TRUE(p.has_value());
        auto files = engine::pack::collect_game_files(game.path(), *p);
        EXPECT_TRUE(files.has_value()) << (files ? "" : files.error().message);
        return files ? *files : engine::pack::GameFiles{};
    }
};

const engine::pack::PackFile* find(const engine::pack::GameFiles& f, const std::string& path) {
    const auto it = std::find_if(f.files.begin(), f.files.end(),
                                 [&](const engine::pack::PackFile& p) { return p.path == path; });
    return it == f.files.end() ? nullptr : &*it;
}

TEST_F(CommercialImport, SourceFilesAreNeverCollected) {
    const auto files = collect();
    const std::string army = k_army;
    for (const char* source : {"/FBX/Soldier.fbx", "/Textures/soldier_d.tga", "/provenance.json",
                               "/LICENSE.md", "/Readme.txt", "/.gitignore"}) {
        EXPECT_EQ(find(files, army + source), nullptr) << source;
    }
    // Runtime formats are collected, marked as not redistributable.
    const auto* glb = find(files, army + "/FBX/Soldier.glb");
    ASSERT_NE(glb, nullptr);
    EXPECT_FALSE(glb->redistributable);
    EXPECT_EQ(glb->kind, project::FileKind::model);
    ASSERT_NE(find(files, army + "/Audio/reload.wav"), nullptr);
    EXPECT_FALSE(find(files, army + "/Audio/reload.wav")->redistributable);
    // One warning names the import and what was withheld.
    const auto warning = std::find_if(files.warnings.begin(), files.warnings.end(),
                                      [](const std::string& w) { return w.find(k_army) != std::string::npos; });
    ASSERT_NE(warning, files.warnings.end());
    EXPECT_NE(warning->find("5 source file(s)"), std::string::npos) << *warning;
    // The open import is untouched.
    ASSERT_NE(find(files, "assets/imported/kenney/nature/tree.gltf"), nullptr);
    EXPECT_TRUE(find(files, "assets/imported/kenney/nature/tree.gltf")->redistributable);
    EXPECT_NE(find(files, "assets/imported/kenney/nature/LICENSE.md"), nullptr);
}

TEST_F(CommercialImport, ModelsShipOnlyCooked) {
    engine::pack::StageOptions o;
    o.project_root = game.path();
    auto p = project::load_game_project(game.path());
    ASSERT_OK(p);
    o.project = *p;
    o.files = collect();
    o.data_dir = out.path() / "data";
    o.shader_dir = out.path() / "shaders";
    // No quat-cook: refused, naming the model and why.
    auto staged = engine::pack::stage_game_data(o);
    ASSERT_ERR(staged);
    EXPECT_NE(staged.error().message.find("Soldier.glb"), std::string::npos) << staged.error().message;
    EXPECT_NE(staged.error().message.find("not redistribution"), std::string::npos) << staged.error().message;

#if !defined(_WIN32)
    // A stand-in quat-cook: the cooked model (no external files) replaces
    // the original, whose PNG is then no longer shipped.
    const std::string cooked = glb(R"({"asset":{"version":"2.0"},"generator":"cooked"})");
    out.write("cooked.glb", cooked);
    out.write("quat-cook", "#!/bin/sh\ncase \"$2\" in\n"
                           "*.glb) cp '" + (out.path() / "cooked.glb").string() + "' \"$2\" ;;\n"
                           "*) printf '{\"asset\":{\"version\":\"2.0\"}}' > \"$2\" ;;\nesac\n");
    fs::permissions(out.path() / "quat-cook", fs::perms::owner_all);
    o.quat_cook = out.path() / "quat-cook";
    o.data_dir = out.path() / "data2";
    auto m = engine::pack::stage_game_data(o);
    ASSERT_OK(m);
    const std::string army = k_army;
    EXPECT_TRUE(out.exists("data2/" + army + "/FBX/Soldier.glb"));
    EXPECT_EQ(out.read("data2/" + army + "/FBX/Soldier.glb"), cooked);
    for (const char* source : {"/FBX/Soldier.fbx", "/Textures/soldier_d.tga", "/provenance.json",
                               "/LICENSE.md", "/Readme.txt", "/Textures/soldier_d.png"}) {
        EXPECT_FALSE(out.exists("data2/" + army + source)) << source;
    }
    // A texture and a sound the game uses directly ship byte for byte in
    // their runtime format (docs/asset-import.md, "Packaging").
    EXPECT_EQ(out.read("data2/" + army + "/UI/badge.png"), "png");
    EXPECT_EQ(out.read("data2/" + army + "/Audio/reload.wav"), "RIFF");
    const auto soldier = std::find_if(m->files.begin(), m->files.end(), [&](const project::ManifestFile& f) {
        return f.path == army + "/FBX/Soldier.glb";
    });
    ASSERT_NE(soldier, m->files.end());
    EXPECT_TRUE(soldier->cooked);
#endif
}

TEST(ImportLicences, ProvenanceDecides) {
    quat::test::TempProject dir{"quat_import_licences"};
    dir.write("assets/a/provenance.json", R"({"redistributable": false})");
    dir.write("assets/b/provenance.json", R"({"redistributable": true})");
    dir.write("assets/c/provenance.json", R"({"license": "CC-BY-4.0"})");
    dir.write("assets/d/provenance.json", "{not json");
    dir.write("assets/e/provenance.json", R"({"redistributable": "no"})");
    engine::pack::ImportLicences l(dir.path());
    EXPECT_EQ(l.restricted_import("assets/a/deep/x.glb"), "assets/a");
    EXPECT_EQ(l.restricted_import("assets/b/x.glb"), std::nullopt);
    EXPECT_EQ(l.restricted_import("assets/c/x.glb"), std::nullopt);
    EXPECT_EQ(l.restricted_import("assets/d/x.glb"), "assets/d"); // unreadable: restricted
    EXPECT_EQ(l.restricted_import("assets/e/x.glb"), "assets/e"); // malformed: restricted
    EXPECT_EQ(l.restricted_import("assets/f/x.glb"), std::nullopt);
    EXPECT_EQ(l.restricted_import("x.glb"), std::nullopt);
    EXPECT_TRUE(engine::pack::is_runtime_format("a/b.GLB"));
    EXPECT_FALSE(engine::pack::is_runtime_format("a/b.fbx"));
    EXPECT_FALSE(engine::pack::is_runtime_format("a/provenance.json"));
}

} // namespace
