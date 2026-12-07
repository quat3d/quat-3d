// prefab.read and prefab.create_variant over the remote surface (ROADMAP E3.1).

#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "remote/world_fixture.hpp"
#include "support/temp_dir.hpp"

namespace quat::test {
namespace {

namespace fs = std::filesystem;
namespace rc = engine::remote::rpc_code;

constexpr const char* k_guid_u = "000000000000a5a50000000000000011";

class PrefabCommands : public WorldCommands {
protected:
    TempDir project{"prefab"};

    void put(const std::string& relative, const std::string& content) {
        const fs::path p = project.path() / relative;
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary | std::ios::trunc) << content;
    }

    void SetUp() override {
        services.project_root = [this] { return project.path(); };
        register_commands();
        put("assets/u.prefab.json", R"({"format": 1, "nodes": [
          {"id": "a1b2c3d4", "parent": null, "name": "Unit", "components": {"point_light": {"radius": 4.0}}},
          {"id": "7e10aa02", "parent": "a1b2c3d4", "name": "Body", "components": {}}]})");
        put("assets/u.prefab.json.meta", std::string(R"({"format":1,"guid":")") + k_guid_u + R"(","kind":"prefab"})");
    }
};

TEST_F(PrefabCommands, ReadReturnsTheDocumentAndTheResolvedNodes) {
    const Json r = ok("prefab.read", {{"prefab", "assets/u.prefab.json"}, {"resolved", true}});
    EXPECT_EQ(r["guid"], k_guid_u);
    EXPECT_EQ(r["variant"], false);
    EXPECT_EQ(r["document"]["nodes"].size(), 2U);
    EXPECT_EQ(r["resolved"]["node_count"], 2);
    EXPECT_EQ(r["resolved"]["nodes"][0]["name"], "Unit");
    EXPECT_EQ(ok("prefab.read", {{"prefab", std::string("guid:") + k_guid_u}})["path"], "assets/u.prefab.json");
}

TEST_F(PrefabCommands, ReadErrorsUseTheRightCodes) {
    err("prefab.read", Json::object(), rc::invalid_params);
    err("prefab.read", {{"prefab", 3}}, rc::invalid_params);
    err("prefab.read", {{"prefab", "assets/none.prefab.json"}}, rc::not_found);
    err("prefab.read", {{"prefab", "assets/u.prefab.json"}, {"colour", 1}}, rc::invalid_params);
}

TEST_F(PrefabCommands, CreateVariantWritesAPrefabThatReadsBack) {
    const Json made = ok("prefab.create_variant",
                         {{"base", "assets/u.prefab.json"},
                          {"path", "assets/vet.prefab.json"},
                          {"overrides", {{"overrides", {{"", {{"name", "Veteran"}}}}}}}});
    EXPECT_EQ(made["path"], "assets/vet.prefab.json");
    EXPECT_EQ(made["base"]["guid"], k_guid_u);
    EXPECT_TRUE(fs::exists(project.path() / "assets/vet.prefab.json.meta"));
    const Json read = ok("prefab.read", {{"prefab", "guid:" + made["guid"].get<std::string>()}, {"resolved", true}});
    EXPECT_EQ(read["variant"], true);
    EXPECT_EQ(read["resolved"]["nodes"][0]["name"], "Veteran");
    err("prefab.create_variant", {{"base", "assets/u.prefab.json"}, {"path", "assets/vet.prefab.json"}}, rc::invalid_params);
    err("prefab.create_variant", {{"base", "assets/u.prefab.json"}, {"path", "elsewhere/x.prefab.json"}}, rc::invalid_params); // outside the asset roots
    err("prefab.create_variant", {{"base", "assets/none.prefab.json"}, {"path", "assets/x.prefab.json"}}, rc::not_found);
    err("prefab.create_variant", {{"base", "assets/u.prefab.json"}, {"path", "assets/x.prefab.json"},
                                  {"overrides", {{"overrides", {{"", {{"set", {{"warp_drive", Json::object()}}}}}}}}}}, rc::invalid_params);
    EXPECT_FALSE(fs::exists(project.path() / "assets/x.prefab.json"));
}

} // namespace
} // namespace quat::test
