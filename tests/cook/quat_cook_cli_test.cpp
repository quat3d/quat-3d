// The quat-cook program against a project (ROADMAP E2.4): --project reads the
// input's .meta, a flag overrides a stored setting and says so, --stamp records
// the cook, --check reports stale cooks.

#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset_db/cook_stamp.hpp"
#include "engine/core/child_process.hpp"
#include "engine/core/utf8_path.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr const char* k_triangle =
    R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"tri","mesh":0}],)"
    R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],)"
    R"("buffers":[{"byteLength":44,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIAAAA="}],)"
    R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],)"
    R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
    R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}]})";

struct CookRun {
    int         code = -1;
    std::string output;
};

[[nodiscard]] CookRun quat_cook(const std::vector<std::string>& args) {
    auto r = engine::core::run_process(fs::path(QUAT_COOK_EXE), std::span<const std::string>(args));
    if (!r) return {-1, r.error().message};
    return {r->exit_code, r->output};
}

[[nodiscard]] std::string path(const fs::path& p) { return engine::core::path_to_utf8(p); }

struct Fixture {
    quat::test::TempProject p{"quat_cook_cli"};
    Fixture() {
        p.write("assets/m.gltf", k_triangle);
        p.write("assets/m.gltf.meta",
                R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"scale":3,"up_axis":"z"}})");
    }
    [[nodiscard]] json cooked_nodes(const std::string& rel) const {
        std::ifstream in(p.path() / rel, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        return json::parse(text, nullptr, false);
    }
};

TEST(QuatCookCli, TheMetaSettingsDriveTheCookAndTheStampRecordsIt) {
    Fixture f;
    const fs::path out = f.p.path() / "cooked/assets/m.gltf";
    fs::create_directories(out.parent_path());
    const CookRun r = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path()), "--stamp"});
    ASSERT_EQ(r.code, 0) << r.output;
    const json doc = f.cooked_nodes("cooked/assets/m.gltf");
    ASSERT_TRUE(doc.is_object()) << r.output;
    const json& root = doc["nodes"][doc["scenes"][0]["nodes"][0].get<std::size_t>()];
    EXPECT_EQ(root["scale"], (json{3.0, 3.0, 3.0})) << "scale 3 from the meta";
    EXPECT_TRUE(root.contains("rotation")) << "up_axis z from the meta";
    EXPECT_TRUE(fs::exists(engine::asset_db::cook_stamp_path(out)));
    EXPECT_EQ(r.output.find("overrides"), std::string::npos) << "no flag, no override: " << r.output;
    // The cook the check sees is current.
    const CookRun check = quat_cook({"--check", "--project", path(f.p.path())});
    EXPECT_EQ(check.code, 0) << check.output;
    EXPECT_NE(check.output.find("assets/m.gltf: cooked"), std::string::npos) << check.output;
}

TEST(QuatCookCli, AFailedCookLeavesNoStampThatVouchesForTheOldOutput) {
    Fixture f;
    const fs::path out = f.p.path() / "cooked/assets/m.gltf";
    fs::create_directories(out.parent_path());
    ASSERT_EQ(quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path()), "--stamp"}).code, 0);
    ASSERT_TRUE(fs::exists(engine::asset_db::cook_stamp_path(out)));
    // The next cook dies (the source is no glTF): the old stamp must not stay beside the old output.
    f.p.write("assets/m.gltf", "not a gltf");
    const CookRun failed = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path()), "--stamp"});
    EXPECT_NE(failed.code, 0) << failed.output;
    EXPECT_FALSE(fs::exists(engine::asset_db::cook_stamp_path(out)));
    const CookRun check = quat_cook({"--check", "--project", path(f.p.path())});
    EXPECT_EQ(check.code, 1) << "the output without a stamp is stale: " << check.output;
}

TEST(QuatCookCli, AFlagOverridesAStoredSettingAndLogsIt) {
    Fixture f;
    const fs::path out = f.p.path() / "out.gltf";
    const CookRun      r = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path()), "--lods", "2",
                                  "--simplify", "0.5"});
    ASSERT_EQ(r.code, 0) << r.output;
    EXPECT_EQ(r.output.find("overrides"), std::string::npos) << "the meta stores neither flag: " << r.output;
    // A stored setting is logged when a flag changes it.
    f.p.write("assets/m.gltf.meta",
              R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"lods":3}})");
    const CookRun overridden = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path()), "--lods", "2"});
    ASSERT_EQ(overridden.code, 0) << overridden.output;
    EXPECT_NE(overridden.output.find("--lods 2 overrides import.lods 3"), std::string::npos) << overridden.output;
    EXPECT_NE(overridden.output.find("assets/m.gltf.meta"), std::string::npos) << overridden.output;
}

TEST(QuatCookCli, WithoutAProjectTheFlagsAloneApplyAndABadMetaIsAnError) {
    Fixture f;
    const fs::path out = f.p.path() / "plain.gltf";
    const CookRun      plain = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out)});
    ASSERT_EQ(plain.code, 0) << plain.output;
    const json doc = f.cooked_nodes("plain.gltf");
    EXPECT_EQ(doc["nodes"].size(), 1U) << "the meta is not read without --project";
    f.p.write("assets/m.gltf.meta",
              R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"nope":1}})");
    const CookRun bad = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path())});
    EXPECT_EQ(bad.code, 1) << bad.output;
    EXPECT_NE(bad.output.find("nope"), std::string::npos) << bad.output;
    const CookRun outside = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path() / "assets/sub")});
    EXPECT_EQ(outside.code, 2) << "the input is not inside --project: " << outside.output;
    const CookRun stamp_alone = quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--stamp"});
    EXPECT_NE(stamp_alone.code, 0) << "--stamp needs --project";
}

TEST(QuatCookCli, CheckExitsOneForAStaleCookAndTwoForAnError) {
    Fixture f;
    const fs::path out = f.p.path() / "cooked/assets/m.gltf";
    fs::create_directories(out.parent_path());
    ASSERT_EQ(quat_cook({path(f.p.path() / "assets/m.gltf"), path(out), "--project", path(f.p.path()), "--stamp"}).code, 0);
    EXPECT_EQ(quat_cook({"--check", "--project", path(f.p.path())}).code, 0);
    // The settings change: the cook is stale.
    f.p.write("assets/m.gltf.meta",
              R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"scale":4}})");
    const CookRun stale = quat_cook({"--check", "--project", path(f.p.path())});
    EXPECT_EQ(stale.code, 1) << stale.output;
    EXPECT_NE(stale.output.find("assets/m.gltf: stale"), std::string::npos) << stale.output;
    const CookRun one = quat_cook({"--check", "--project", path(f.p.path()), "--asset", "assets/m.gltf"});
    EXPECT_EQ(one.code, 1) << one.output;
    // A model that was never cooked is not stale in the listing, but asking for it by name says it needs a cook.
    f.p.write("assets/n.gltf", k_triangle);
    const CookRun uncooked = quat_cook({"--check", "--project", path(f.p.path()), "--asset", "assets/n.gltf"});
    EXPECT_EQ(uncooked.code, 1) << uncooked.output;
    EXPECT_NE(uncooked.output.find("uncooked"), std::string::npos) << uncooked.output;
    EXPECT_EQ(quat_cook({"--check"}).code, 2) << "needs --project";
    f.p.write("assets/m.gltf.meta",
              R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"nope":1}})");
    EXPECT_EQ(quat_cook({"--check", "--project", path(f.p.path()), "--asset", "assets/m.gltf"}).code, 2);
}

} // namespace
