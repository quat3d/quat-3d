// asset.list (issue #278): every asset kind under the project's asset roots,
// with kinds from the one extension table the editor's asset browser uses,
// content checks for scenes and animations, filters, and path confinement.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "engine/asset/asset_kind.hpp"
#include "remote/world_fixture.hpp"
#include "support/temp_dir.hpp"

namespace quat::test {
namespace {

namespace fs = std::filesystem;
namespace rc = engine::remote::rpc_code;
using engine::asset::AssetKind;

// A binary glTF container holding only a JSON chunk.
std::string glb(const std::string& json) {
    std::string chunk = json;
    while (chunk.size() % 4 != 0) chunk += ' ';
    const auto u32 = [](std::uint32_t v) {
        return std::string{static_cast<char>(v & 0xFFU), static_cast<char>((v >> 8) & 0xFFU),
                           static_cast<char>((v >> 16) & 0xFFU), static_cast<char>((v >> 24) & 0xFFU)};
    };
    const auto total = static_cast<std::uint32_t>(12 + 8 + chunk.size());
    return "glTF" + u32(2) + u32(total) + u32(static_cast<std::uint32_t>(chunk.size())) + "JSON" + chunk;
}

class AssetList : public WorldCommands {
protected:
    TempDir project{"asset-list"};

    void put(const std::string& relative, const std::string& content = "x") {
        const fs::path p = project.path() / relative;
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary | std::ios::trunc) << content;
    }

    void SetUp() override {
        services.project_root = [this] { return project.path(); };
        register_commands();
        put("assets/meshes/crate.glb", glb(R"({"asset":{"version":"2.0"},"meshes":[{}]})"));
        put("assets/meshes/rig.gltf", R"({"asset":{"version":"2.0"},"meshes":[{}],"animations":[{},{}]})");
        put("assets/anim/walk.gltf", R"({"asset":{"version":"2.0"},"animations":[{}]})");
        put("assets/textures/bark.PNG");
        put("assets/sky/sunset.hdr");
        put("assets/audio/hit.wav", std::string(100, 'a'));
        put("assets/input/actions.json", R"({"actions":[]})");
        put("assets/scripts/player.lua");
        put("assets/.cache/stale.png");
        put("scenes/level.json", R"({"entities":[]})");
        put("notes.png"); // outside the asset roots
    }

    [[nodiscard]] static const Json* find(const Json& out, const std::string& path) {
        for (const Json& a : out["assets"]) {
            if (a["path"] == path) return &a;
        }
        return nullptr;
    }
};

TEST_F(AssetList, ListsEveryKindUnderTheAssetRoots) {
    const Json out = ok("asset.list");
    ASSERT_TRUE(out["assets"].is_array());
    EXPECT_EQ(out["searched"], Json::array({"assets", "scenes"})) << "sample-assets does not exist";
    const auto kind = [&out](const std::string& path) -> std::string {
        const Json* a = find(out, path);
        return a != nullptr ? (*a)["kind"].get<std::string>() : "<missing>";
    };
    EXPECT_EQ(kind("assets/meshes/crate.glb"), "model");
    EXPECT_EQ(kind("assets/meshes/rig.gltf"), "model") << "meshes and animations: a model";
    EXPECT_EQ(kind("assets/anim/walk.gltf"), "animation") << "animations only";
    EXPECT_EQ(kind("assets/textures/bark.PNG"), "texture") << "extensions are case-insensitive";
    EXPECT_EQ(kind("assets/sky/sunset.hdr"), "hdri");
    EXPECT_EQ(kind("assets/audio/hit.wav"), "audio");
    EXPECT_EQ(kind("assets/input/actions.json"), "data");
    EXPECT_EQ(kind("assets/scripts/player.lua"), "script");
    EXPECT_EQ(kind("scenes/level.json"), "scene");
    EXPECT_EQ(find(out, "assets/.cache/stale.png"), nullptr) << "hidden folders are skipped";
    EXPECT_EQ(find(out, "notes.png"), nullptr) << "outside the asset roots";
    EXPECT_EQ((*find(out, "assets/audio/hit.wav"))["bytes"], 100);
    EXPECT_EQ((*find(out, "assets/meshes/rig.gltf"))["animations"], 2);
    EXPECT_EQ((*find(out, "assets/meshes/crate.glb"))["animations"], 0) << "the .glb JSON chunk is read";
    EXPECT_FALSE(out.contains("truncated"));
    // Sorted by path.
    for (std::size_t i = 1; i < out["assets"].size(); ++i) {
        EXPECT_LT(out["assets"][i - 1]["path"], out["assets"][i]["path"]);
    }
}

TEST_F(AssetList, FiltersByKindFolderAndGlob) {
    const auto paths = [this](const Json& params) {
        Json list = Json::array();
        // Keep the reply alive: a range-for over ok(...)["assets"] would
        // dangle (temporary lifetime extension there is C++23, P2718).
        const Json out = ok("asset.list", params);
        for (const Json& a : out["assets"]) list.push_back(a["path"]);
        return list;
    };
    EXPECT_EQ(paths({{"kind", "model"}}),
              Json::array({"assets/anim/walk.gltf", "assets/meshes/crate.glb", "assets/meshes/rig.gltf"}))
        << "model: every glTF";
    EXPECT_EQ(paths({{"kind", "animation"}}), Json::array({"assets/anim/walk.gltf", "assets/meshes/rig.gltf"}))
        << "animation: every glTF that carries animations";
    EXPECT_EQ(paths({{"kind", "scene"}}), Json::array({"scenes/level.json"}));
    EXPECT_EQ(paths({{"kind", "data"}}), Json::array({"assets/input/actions.json"}));
    EXPECT_EQ(paths({{"kind", "hdri"}}), Json::array({"assets/sky/sunset.hdr"}));
    EXPECT_EQ(paths({{"kind", "texture"}}), Json::array({"assets/textures/bark.PNG"}));
    EXPECT_EQ(paths({{"kind", "audio"}}), Json::array({"assets/audio/hit.wav"}));
    EXPECT_EQ(paths({{"kind", "any"}, {"under", "assets/meshes"}}),
              Json::array({"assets/meshes/crate.glb", "assets/meshes/rig.gltf"}));
    EXPECT_EQ(paths({{"under", "."}, {"glob", "*.png"}}), Json::array({"notes.png"}))
        << "a glob without '/' matches file names; under widens the search";
    EXPECT_EQ(paths({{"glob", "assets/*/*.gltf"}}), Json::array({"assets/anim/walk.gltf", "assets/meshes/rig.gltf"}));
    EXPECT_EQ(paths({{"glob", "assets/*.gltf"}}), Json::array()) << "'*' stays inside one folder";
    EXPECT_EQ(paths({{"glob", "assets/**.gltf"}}), Json::array({"assets/anim/walk.gltf", "assets/meshes/rig.gltf"}));
    EXPECT_EQ(paths({{"glob", "?it.wav"}}), Json::array({"assets/audio/hit.wav"}));

    const Json limited = ok("asset.list", {{"limit", 2}});
    EXPECT_EQ(limited["assets"].size(), 2U);
    EXPECT_EQ(limited["truncated"], true);
}

TEST_F(AssetList, RefusesBadParametersAndEscapes) {
    const auto has = [](const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; };
    EXPECT_TRUE(has(err("asset.list", {{"kind", "mesh"}}, rc::invalid_params), "unknown kind 'mesh'"));
    EXPECT_TRUE(has(err("asset.list", {{"kind", "mesh"}}, rc::invalid_params), "animation"));
    EXPECT_TRUE(has(err("asset.list", {{"under", "../"}}, rc::invalid_params), "under"));
    EXPECT_TRUE(has(err("asset.list", {{"under", "/etc"}}, rc::invalid_params), "under"));
    EXPECT_TRUE(has(err("asset.list", {{"under", "assets/nothing"}}, rc::not_found), "no folder"));
    err("asset.list", {{"limit", 0}}, rc::invalid_params);
    err("asset.list", {{"limit", 10001}}, rc::invalid_params);
    EXPECT_TRUE(has(err("asset.list", {{"kinds", "model"}}, rc::invalid_params), "unknown field"));
    EXPECT_TRUE(has(err("asset.list", {{"glob", 7}}, rc::invalid_params), "glob"));

#if !defined(_WIN32)
    // A symlink to a file outside the project is not listed.
    TempDir outside{"asset-list-outside"};
    std::ofstream(outside.path() / "secret.png") << "x";
    std::error_code ec;
    fs::create_symlink(outside.path() / "secret.png", project.path() / "assets/textures/link.png", ec);
    ASSERT_FALSE(ec) << ec.message();
    EXPECT_EQ(find(ok("asset.list", {{"kind", "texture"}}), "assets/textures/link.png"), nullptr);
#endif
}

TEST(AssetKinds, OneTableForTheBrowserAndAssetList) {
    using engine::asset::asset_kind_from_extension;
    EXPECT_EQ(asset_kind_from_extension("a/b.GLB"), AssetKind::model);
    EXPECT_EQ(asset_kind_from_extension("sky.hdr"), AssetKind::hdri);
    EXPECT_EQ(asset_kind_from_extension("hit.ogg"), AssetKind::audio);
    EXPECT_EQ(asset_kind_from_extension("level.json"), AssetKind::data) << "scenes need a content check";
    EXPECT_EQ(asset_kind_from_extension("grade.cube"), AssetKind::lut);
    EXPECT_EQ(asset_kind_from_extension("README"), AssetKind::other);
    for (const AssetKind k : engine::asset::asset_kinds()) {
        EXPECT_EQ(engine::asset::asset_kind_from_name(engine::asset::asset_kind_name(k)), k);
    }
    EXPECT_FALSE(engine::asset::asset_kind_from_name("any").has_value());
}

TEST(AssetListBare, UnavailableWithoutAProjectRoot) {
    engine::scene::Scene scene;
    engine::remote::RpcServer server;
    engine::remote::register_world_commands(server, scene, {});
    const auto r = server.call("asset.list", Json::object());
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, rc::unavailable);
}

} // namespace
} // namespace quat::test
