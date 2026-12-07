// asset.set_import and asset.cook_job (ROADMAP E2.4): the JSON surface behind the
// remote methods, the quat-mcp tools and the Lua `assets` table.

#include <chrono>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_db_api.hpp"
#include "engine/asset_db/cook_jobs.hpp"
#include "engine/asset_db/cook_stamp.hpp"
#include "engine/asset_db/import_settings.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace engine::asset_db;
using nlohmann::json;
using quat::test::guid_n;
using quat::test::meta_text;

struct Fixture {
    quat::test::TempProject p{"quat_setimport"};
    AssetDatabase           db{p.path()};
    Fixture() {
        p.write("assets/m.glb", "glb");
        p.write("assets/m.glb.meta", meta_text(guid_n(1), "model"));
        p.write("assets/t.png", "png");
        p.write("assets/t.png.meta", meta_text(guid_n(2), "texture"));
        p.write("assets/s.lua", "x = 1");
        p.write("assets/s.lua.meta", meta_text(guid_n(3), "script"));
        p.write("assets/bare.png", "png");
    }
};

TEST(SetImport, StoresOnlyTheOverridesInTheMetaAndAnswersTheEffectiveSettings) {
    Fixture f;
    auto    r = asset_set_import(f.db, json{{"path", "assets/m.glb"}, {"import", {{"lods", 3}, {"scale", 1.0}, {"colliders", "convex"}}}});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ((*r)["guid"], guid_to_string(guid_n(1)));
    EXPECT_EQ((*r)["import"], (json{{"colliders", "convex"}, {"lods", 3}})) << "a default spelled out is not stored";
    EXPECT_EQ((*r)["changed"], true);
    EXPECT_EQ((*r)["settings"]["lods"], 3);
    EXPECT_EQ((*r)["settings"]["scale"], 1.0);
    EXPECT_EQ((*r)["cook"], "uncooked");
    EXPECT_EQ((*r)["stale"], false);
    // The file on disk holds the overrides, in the documented layout.
    const std::string meta = f.p.read("assets/m.glb.meta");
    EXPECT_NE(meta.find("\"lods\": 3"), std::string::npos) << meta;
    EXPECT_EQ(meta.find("scale"), std::string::npos) << meta;
    auto info = asset_info(f.db, json{{"guid", guid_to_string(guid_n(1))}});
    ASSERT_TRUE(info.has_value()) << info.error().message;
    EXPECT_EQ((*info)["import"], (json{{"colliders", "convex"}, {"lods", 3}}));
    EXPECT_EQ((*info)["settings"]["colliders"], "convex");
    // By GUID, replacing: the earlier overrides go, {} restores the defaults.
    auto again = asset_set_import(f.db, json{{"guid", guid_to_string(guid_n(1))}, {"import", {{"lods", 3}, {"colliders", "convex"}}}});
    ASSERT_TRUE(again.has_value()) << again.error().message;
    EXPECT_EQ((*again)["changed"], false) << "the same overrides write nothing";
    auto reset = asset_set_import(f.db, json{{"path", "assets/m.glb"}, {"import", json::object()}});
    ASSERT_TRUE(reset.has_value()) << reset.error().message;
    EXPECT_EQ((*reset)["import"], json::object());
    EXPECT_EQ((*reset)["changed"], true);
    EXPECT_NE(f.p.read("assets/m.glb.meta").find("\"import\": {}"), std::string::npos);
}

TEST(SetImport, EverySettingKindHasItsSchema) {
    Fixture f;
    EXPECT_OK(asset_set_import(f.db, json{{"path", "assets/t.png"}, {"import", {{"color_space", "linear"}, {"max_size", 512}}}}));
    auto info = asset_info(f.db, json{{"path", "assets/t.png"}});
    ASSERT_TRUE(info.has_value());
    EXPECT_EQ((*info)["settings"]["max_size"], 512);
    EXPECT_FALSE(info->contains("cook")) << "only models are cooked";
}

TEST(SetImport, ABadImportIsAnErrorNamingTheFieldAndWritesNothing) {
    Fixture           f;
    const std::string before = f.p.read("assets/m.glb.meta");
    auto              unknown = asset_set_import(f.db, json{{"path", "assets/m.glb"}, {"import", {{"lod", 2}}}});
    ASSERT_FALSE(unknown.has_value());
    EXPECT_EQ(unknown.error().kind, ApiError::Kind::invalid_params);
    EXPECT_NE(unknown.error().message.find("lod"), std::string::npos) << unknown.error().message;
    EXPECT_NE(unknown.error().message.find("lods"), std::string::npos) << "names the known keys: " << unknown.error().message;
    auto range = asset_set_import(f.db, json{{"path", "assets/m.glb"}, {"import", {{"lods", 9}}}});
    ASSERT_FALSE(range.has_value());
    EXPECT_NE(range.error().message.find("lods"), std::string::npos) << range.error().message;
    EXPECT_EQ(f.p.read("assets/m.glb.meta"), before);
    // A kind without settings takes only {}.
    auto script = asset_set_import(f.db, json{{"path", "assets/s.lua"}, {"import", {{"x", 1}}}});
    ASSERT_FALSE(script.has_value());
    EXPECT_EQ(script.error().kind, ApiError::Kind::invalid_params);
    EXPECT_OK(asset_set_import(f.db, json{{"path", "assets/s.lua"}, {"import", json::object()}}));
}

TEST(SetImport, RejectsBadArgumentsPrecisely) {
    Fixture f;
    EXPECT_FALSE(asset_set_import(f.db, json{{"import", json::object()}}).has_value()) << "no path or guid";
    EXPECT_FALSE(asset_set_import(f.db, json{{"path", "assets/m.glb"}, {"guid", guid_to_string(guid_n(1))}, {"import", json::object()}}).has_value());
    EXPECT_FALSE(asset_set_import(f.db, json{{"path", "assets/m.glb"}}).has_value()) << "import is required";
    EXPECT_FALSE(asset_set_import(f.db, json{{"path", "assets/m.glb"}, {"import", json::array()}}).has_value());
    EXPECT_FALSE(asset_set_import(f.db, json{{"path", "assets/m.glb"}, {"import", json::object()}, {"colour", 1}}).has_value());
    EXPECT_FALSE(asset_set_import(f.db, json{{"path", "../m.glb"}, {"import", json::object()}}).has_value());
    EXPECT_FALSE(asset_set_import(f.db, json{{"guid", "xyz"}, {"import", json::object()}}).has_value());
    auto missing = asset_set_import(f.db, json{{"path", "assets/none.glb"}, {"import", json::object()}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().kind, ApiError::Kind::not_found);
    auto unmanaged = asset_set_import(f.db, json{{"path", "assets/bare.png"}, {"import", json::object()}});
    ASSERT_FALSE(unmanaged.has_value());
    EXPECT_NE(unmanaged.error().message.find("asset.mint"), std::string::npos) << unmanaged.error().message;
    auto unknown_guid = asset_set_import(f.db, json{{"guid", guid_to_string(guid_n(99))}, {"import", json::object()}});
    ASSERT_FALSE(unknown_guid.has_value());
    EXPECT_EQ(unknown_guid.error().kind, ApiError::Kind::not_found);
    const std::string texture_meta = f.p.read("assets/t.png.meta");
    auto              recook = asset_set_import(f.db, json{{"path", "assets/t.png"}, {"import", {{"max_size", 512}}}, {"recook", true}});
    ASSERT_FALSE(recook.has_value()) << "only models are cooked";
    EXPECT_NE(recook.error().message.find("recook"), std::string::npos);
    EXPECT_EQ(f.p.read("assets/t.png.meta"), texture_meta) << "an error response writes nothing";
}

TEST(SetImport, ACookedModelGoesStaleWhenItsSettingsChangeAndCookedAgainWhenStamped) {
    Fixture f;
    f.p.write("assets/g.gltf", R"({"asset":{"version":"2.0"}})");
    ASSERT_OK(f.db.mint("assets/g.gltf"));
    const AssetType model{engine::asset::AssetKind::model, false};
    // A cook of the stored (default) settings: file and stamp.
    auto stamp = model_cook_stamp(f.p.path(), "assets/g.gltf", effective_import(model, json::object()));
    ASSERT_TRUE(stamp.has_value());
    const auto out = cooked_path(f.p.path(), "assets/g.gltf");
    f.p.write("cooked/assets/g.gltf", "cooked");
    ASSERT_OK(write_cook_stamp(out, *stamp));
    auto info = asset_info(f.db, json{{"path", "assets/g.gltf"}});
    ASSERT_TRUE(info.has_value()) << info.error().message;
    EXPECT_EQ((*info)["cook"], "cooked");
    EXPECT_EQ((*info)["stale"], false);
    // Changing a setting makes that cook stale; setting it back makes it current again.
    auto changed = asset_set_import(f.db, json{{"path", "assets/g.gltf"}, {"import", {{"lods", 2}}}});
    ASSERT_TRUE(changed.has_value()) << changed.error().message;
    EXPECT_EQ((*changed)["stale"], true);
    EXPECT_EQ((*changed)["cook"], "stale");
    auto restored = asset_set_import(f.db, json{{"path", "assets/g.gltf"}, {"import", json::object()}});
    ASSERT_TRUE(restored.has_value());
    EXPECT_EQ((*restored)["stale"], false);
    // Editing the source also makes it stale.
    f.p.write("assets/g.gltf", R"({"asset":{"version":"2.0"},"scene":0})");
    auto edited = asset_info(f.db, json{{"path", "assets/g.gltf"}});
    ASSERT_TRUE(edited.has_value());
    EXPECT_EQ((*edited)["stale"], true);
}

#if !defined(_WIN32)
// A stand-in quat-cook: a shell script that records its arguments and writes the output.
[[nodiscard]] std::filesystem::path fake_cook(const quat::test::TempProject& p, const std::string& body) {
    p.write("tools/quat-cook", "#!/bin/sh\n" + body + "\n");
    const auto path = p.path() / "tools" / "quat-cook";
    std::filesystem::permissions(path, std::filesystem::perms::owner_all);
    return path;
}

TEST(CookJobs, ARecookRunsQuatCookWithTheProjectAndStampFlagsAndReportsDone) {
    Fixture f;
    f.p.write("assets/g.gltf", "{}");
    ASSERT_OK(f.db.mint("assets/g.gltf"));
    const auto exe = fake_cook(f.p, "echo \"$@\" > \"$2.args\"\necho cooked > \"$2\"\necho done-line");
    auto       id = CookJobs::instance().start(f.p.path(), "assets/g.gltf", exe);
    ASSERT_TRUE(id.has_value()) << id.error().message;
    ASSERT_TRUE(CookJobs::instance().wait(*id, std::chrono::seconds(30)));
    const json status = CookJobs::instance().status(*id);
    EXPECT_EQ(status["state"], "done") << status.dump();
    EXPECT_EQ(status["path"], "assets/g.gltf");
    EXPECT_NE(status["output"].get<std::string>().find("done-line"), std::string::npos);
    const std::string args = f.p.read("cooked/assets/g.gltf.args");
    EXPECT_NE(args.find("--project"), std::string::npos) << args;
    EXPECT_NE(args.find("--stamp"), std::string::npos) << args;
    EXPECT_NE(args.find("assets/g.gltf"), std::string::npos) << args;
    EXPECT_TRUE(f.p.exists("cooked/assets/g.gltf"));
    auto listed = asset_cook_job(f.db, json::object());
    ASSERT_TRUE(listed.has_value());
    EXPECT_GE((*listed)["jobs"].size(), 1U);
    auto one = asset_cook_job(f.db, json{{"id", *id}});
    ASSERT_TRUE(one.has_value());
    EXPECT_EQ((*one)["state"], "done");
}

TEST(CookJobs, AFailingCookIsReportedAndARunningOneCanBeCancelled) {
    Fixture f;
    f.p.write("assets/g.gltf", "{}");
    ASSERT_OK(f.db.mint("assets/g.gltf"));
    const auto bad = fake_cook(f.p, "echo boom >&2\nexit 3");
    auto       failing = CookJobs::instance().start(f.p.path(), "assets/g.gltf", bad);
    ASSERT_TRUE(failing.has_value()) << failing.error().message;
    ASSERT_TRUE(CookJobs::instance().wait(*failing, std::chrono::seconds(30)));
    const json s = CookJobs::instance().status(*failing);
    EXPECT_EQ(s["state"], "failed") << s.dump();
    EXPECT_NE(s["error"].get<std::string>().find("3"), std::string::npos);
    EXPECT_NE(s["output"].get<std::string>().find("boom"), std::string::npos);

    const auto slow = fake_cook(f.p, "sleep 30");
    auto       running = CookJobs::instance().start(f.p.path(), "assets/g.gltf", slow);
    ASSERT_TRUE(running.has_value()) << running.error().message;
    EXPECT_EQ(CookJobs::instance().status(*running)["state"], "running");
    auto twice = CookJobs::instance().start(f.p.path(), "assets/g.gltf", slow);
    ASSERT_FALSE(twice.has_value()) << "one cook per asset at a time";
    EXPECT_NE(twice.error().message.find("already"), std::string::npos) << twice.error().message;
    auto cancelled = asset_cook_job(f.db, json{{"id", *running}, {"cancel", true}});
    ASSERT_TRUE(cancelled.has_value()) << cancelled.error().message;
    ASSERT_TRUE(CookJobs::instance().wait(*running, std::chrono::seconds(30)));
    EXPECT_EQ(CookJobs::instance().status(*running)["state"], "cancelled");
    EXPECT_FALSE(asset_cook_job(f.db, json{{"id", "cook-99999"}}).has_value());
    EXPECT_FALSE(asset_cook_job(f.db, json{{"cancel", true}}).has_value()) << "cancel needs an id";
    EXPECT_FALSE(CookJobs::instance().start(f.p.path(), "../x.gltf", bad).has_value());
}
#endif

} // namespace
