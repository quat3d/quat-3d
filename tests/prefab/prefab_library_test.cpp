// The prefab library and the JSON surface over it (ROADMAP E3.1): loading through the asset
// database (GUID first), caching until a file of the chain changes, prefab.read and
// prefab.create_variant.

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include "asset_db/asset_db_support.hpp"
#include "engine/prefab/library.hpp"
#include "engine/prefab/prefab_api.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace engine::prefab {
// Friend of PrefabLibrary: the test seam for the cache race.
struct PrefabLibraryTestAccess {
    static void set_after_resolve_hook(PrefabLibrary& lib, std::function<void()> hook) { lib.after_resolve_ = std::move(hook); }
};
} // namespace engine::prefab

namespace {

namespace fs = std::filesystem;
using namespace engine::prefab;
using nlohmann::json;
using quat::test::guid_n;
using quat::test::meta_text;

[[nodiscard]] std::string g(std::uint64_t n) { return engine::asset_db::guid_to_string(guid_n(n)); }

const char* const k_unit = R"({"format": 1, "nodes": [
  {"id": "a1b2c3d4", "parent": null, "name": "Unit", "components": {"point_light": {"radius": 4.0}}},
  {"id": "7e10aa02", "parent": "a1b2c3d4", "name": "Body", "components": {"point_light": {"radius": 1.0}}}]})";

struct Project {
    quat::test::TempProject                          p{"quat_prefab_lib"};
    std::shared_ptr<engine::asset_db::AssetDatabase> db = std::make_shared<engine::asset_db::AssetDatabase>(p.path());
    Project() {
        p.write("assets/units/unit.prefab.json", k_unit);
        p.write("assets/units/unit.prefab.json.meta", meta_text(guid_n(1), "prefab"));
        p.write("assets/units/vet.prefab.json",
                R"({"format": 1, "base": {"guid": ")" + g(1) + R"(", "path": "assets/units/unit.prefab.json"},
                    "overrides": {"": {"name": "Veteran", "set": {"point_light": {"radius": 5}}}}})");
        p.write("assets/units/vet.prefab.json.meta", meta_text(guid_n(2), "prefab"));
        p.write("assets/notes.json", "{}");
        p.write("assets/notes.json.meta", meta_text(guid_n(3), "data"));
        scan();
    }
    void scan() { ASSERT_TRUE(db->scan(quat::test::plain_scan()).has_value()); }
};

TEST(PrefabLibrary, LoadsByGuidFirstThenByPathAndSaysWhatIsWrong) {
    Project f;
    PrefabLibrary lib(f.p.path(), f.db);
    auto by_guid = lib.load(PrefabRef{g(1), "assets/stale/hint.prefab.json"});
    ASSERT_TRUE(by_guid.has_value()) << by_guid.error().message;
    EXPECT_EQ(by_guid->ref.path, "assets/units/unit.prefab.json") << "the GUID wins over a stale hint";
    EXPECT_EQ(by_guid->ref.guid, g(1));
    EXPECT_NE(by_guid->content_hash, 0U);
    auto by_path = lib.load(PrefabRef{"", "assets/units/unit.prefab.json"});
    ASSERT_TRUE(by_path.has_value());
    EXPECT_EQ(by_path->ref.guid, g(1)) << "the canonical reference has the GUID";
    auto missing = lib.load(PrefabRef{g(99), "assets/units/gone.prefab.json"});
    ASSERT_FALSE(missing.has_value());
    EXPECT_NE(missing.error().message.find(g(99)), std::string::npos) << missing.error().message;
    EXPECT_NE(missing.error().message.find("gone.prefab.json"), std::string::npos) << missing.error().message;
    auto wrong_kind = lib.load(PrefabRef{"", "assets/notes.json"});
    ASSERT_FALSE(wrong_kind.has_value());
    EXPECT_NE(wrong_kind.error().message.find("not a prefab"), std::string::npos) << wrong_kind.error().message;
    f.p.write("assets/units/bad.prefab.json", "{\"format\": 1, \"nodes\": [");
    f.p.write("assets/units/bad.prefab.json.meta", meta_text(guid_n(4), "prefab"));
    f.scan();
    auto bad = lib.load(PrefabRef{"", "assets/units/bad.prefab.json"});
    ASSERT_FALSE(bad.has_value());
    EXPECT_NE(bad.error().message.find("bad.prefab.json"), std::string::npos) << bad.error().message;
    EXPECT_NE(bad.error().message.find("not valid JSON"), std::string::npos) << bad.error().message;
}

TEST(PrefabLibrary, ResolvesAVariantThroughTheDatabaseAndFollowsAMovedBase) {
    Project f;
    PrefabLibrary lib(f.p.path(), f.db);
    auto          r = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ((*r)->nodes[0].name, "Veteran");
    EXPECT_EQ((*r)->nodes[0].components["point_light"]["radius"], 5);
    EXPECT_EQ((*r)->chain.size(), 2U);
    // The base moves: the variant's base path is now a stale hint; the GUID still finds it.
    ASSERT_OK(f.db->move("assets/units/unit.prefab.json", "assets/units/infantry/unit.prefab.json"));
    lib.clear();
    auto again = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_TRUE(again.has_value()) << again.error().message;
    EXPECT_EQ((*again)->chain[1].ref.path, "assets/units/infantry/unit.prefab.json");
    // The base deleted: an error naming the variant and the base.
    ASSERT_TRUE(f.db->trash("assets/units/infantry/unit.prefab.json", "t1").has_value());
    lib.clear();
    auto broken = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_FALSE(broken.has_value());
    EXPECT_NE(broken.error().message.find("vet.prefab.json"), std::string::npos) << broken.error().message;
    EXPECT_NE(broken.error().message.find(g(1)), std::string::npos) << broken.error().message;
}

TEST(PrefabLibrary, CachesUntilAFileOfTheChainChanges) {
    Project f;
    PrefabLibrary lib(f.p.path(), f.db);
    auto          first = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_TRUE(first.has_value());
    auto second = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->get(), second->get()) << "the same immutable snapshot";
    EXPECT_EQ(lib.cached(), 1U);
    // A path-only reference to the same file shares the entry.
    auto by_path = lib.resolved(PrefabRef{"", "assets/units/vet.prefab.json"});
    ASSERT_TRUE(by_path.has_value());
    EXPECT_EQ(by_path->get(), first->get());
    // The base changes on disk (a different size): the variant resolves again.
    f.p.write("assets/units/unit.prefab.json", std::string(k_unit) + "\n\n");
    auto third = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_TRUE(third.has_value());
    EXPECT_NE(third->get(), first->get());
    EXPECT_NE((*third)->hash, (*first)->hash);
    // invalidate drops one entry; clear all.
    EXPECT_EQ(lib.cached(), 1U);
    lib.invalidate(g(2));
    EXPECT_EQ(lib.cached(), 0U);
    ASSERT_TRUE(lib.resolved(PrefabRef{g(1), ""}).has_value());
    ASSERT_TRUE(lib.resolved(PrefabRef{g(2), ""}).has_value());
    EXPECT_EQ(lib.cached(), 2U);
    lib.clear();
    EXPECT_EQ(lib.cached(), 0U);
}

TEST(PrefabLibrary, AFileEditedWhileResolvingIsNotCachedUnderItsNewStamp) {
    Project f;
    PrefabLibrary lib(f.p.path(), f.db);
    // The base is rewritten (different content) after the library read it, before it stamps and caches.
    bool edited = false;
    PrefabLibraryTestAccess::set_after_resolve_hook(lib, [&] {
        if (edited) return;
        edited = true;
        f.p.write("assets/units/unit.prefab.json", std::string(k_unit) + "\n\n");
    });
    auto first = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(lib.cached(), 0U) << "the stamps would have matched content the result was not built from";
    auto second = lib.resolved(PrefabRef{g(2), ""});
    ASSERT_TRUE(second.has_value());
    EXPECT_NE((*second)->hash, (*first)->hash) << "resolved again from the edited file";
    EXPECT_EQ(lib.cached(), 1U);
}

TEST(PrefabLibrary, KeepsTheDiagnosticsOfWhatItResolved) {
    Project f;
    f.p.write("assets/units/odd.prefab.json", R"({"format": 1, "base": "guid:)" + g(1) + R"(", "overrides": {"deadbeef": {"name": "x"}}})");
    f.p.write("assets/units/odd.prefab.json.meta", meta_text(guid_n(5), "prefab"));
    f.scan();
    PrefabLibrary lib(f.p.path(), f.db);
    ASSERT_TRUE(lib.resolved(PrefabRef{g(5), ""}).has_value());
    const auto diagnostics = lib.diagnostics();
    ASSERT_EQ(diagnostics.size(), 1U);
    EXPECT_EQ(diagnostics[0].node, "deadbeef");
}

// ---- prefab.read / prefab.create_variant ----

TEST(PrefabApi, ReadReturnsTheDocumentTheChainAndOptionallyTheResolvedNodes) {
    Project f;
    auto    r = prefab_read_call(f.p.path(), json{{"prefab", "assets/units/vet.prefab.json"}});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ((*r)["guid"], g(2));
    EXPECT_EQ((*r)["path"], "assets/units/vet.prefab.json");
    EXPECT_EQ((*r)["variant"], true);
    EXPECT_EQ((*r)["base"]["guid"], g(1));
    EXPECT_EQ((*r)["document"]["overrides"][""]["name"], "Veteran");
    ASSERT_EQ((*r)["chain"].size(), 2U);
    EXPECT_EQ((*r)["chain"][1]["path"], "assets/units/unit.prefab.json");
    EXPECT_FALSE(r->contains("resolved"));
    auto resolved = prefab_read_call(f.p.path(), json{{"prefab", {{"guid", g(2)}, {"path", "assets/old.prefab.json"}}}, {"resolved", true}});
    ASSERT_TRUE(resolved.has_value()) << resolved.error().message;
    EXPECT_EQ((*resolved)["resolved"]["node_count"], 2);
    EXPECT_EQ((*resolved)["resolved"]["nodes"][0]["path"], "");
    EXPECT_EQ((*resolved)["resolved"]["nodes"][0]["name"], "Veteran");
    EXPECT_EQ((*resolved)["resolved"]["nodes"][1]["parent"], "");
    auto plain = prefab_read_call(f.p.path(), json{{"prefab", "guid:" + g(1)}});
    ASSERT_TRUE(plain.has_value()) << plain.error().message;
    EXPECT_EQ((*plain)["variant"], false);
    EXPECT_EQ((*plain)["document"]["nodes"].size(), 2U);
}

TEST(PrefabApi, ReadErrorsAreSpecific) {
    Project f;
    EXPECT_FALSE(prefab_read_call(f.p.path(), json::object()).has_value());
    EXPECT_FALSE(prefab_read_call(f.p.path(), json{{"prefab", 3}}).has_value());
    EXPECT_FALSE(prefab_read_call(f.p.path(), json{{"prefab", "a"}, {"nope", 1}}).has_value());
    auto missing = prefab_read_call(f.p.path(), json{{"prefab", "assets/units/none.prefab.json"}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().kind, engine::asset_db::ApiError::Kind::not_found);
    auto wrong = prefab_read_call(f.p.path(), json{{"prefab", "assets/notes.json"}});
    ASSERT_FALSE(wrong.has_value());
    EXPECT_NE(wrong.error().message.find("not a prefab"), std::string::npos);
    // A document whose base is gone is still readable; the chain's error is reported, or fails with resolved.
    f.p.write("assets/units/orphan.prefab.json", R"({"format": 1, "base": "guid:)" + g(77) + R"("})");
    f.p.write("assets/units/orphan.prefab.json.meta", meta_text(guid_n(6), "prefab"));
    auto orphan = prefab_read_call(f.p.path(), json{{"prefab", "assets/units/orphan.prefab.json"}});
    ASSERT_TRUE(orphan.has_value()) << orphan.error().message;
    EXPECT_NE((*orphan)["error"].get<std::string>().find(g(77)), std::string::npos);
    EXPECT_FALSE(prefab_read_call(f.p.path(), json{{"prefab", "assets/units/orphan.prefab.json"}, {"resolved", true}}).has_value());
}

TEST(PrefabApi, CreateVariantWritesTheFileAndItsMetaAndItResolves) {
    Project f;
    auto    r = prefab_create_variant_call(
        f.p.path(), json{{"base", "assets/units/unit.prefab.json"},
                         {"path", "assets/units/elite.prefab.json"},
                         {"overrides", {{"overrides", {{"", {{"name", "Elite"}, {"set", {{"point_light", {{"radius", 9}}}}}}}}},
                                        {"added", json::array({{{"id", "11ee00b1"}, {"parent", ""}, {"name", "Star"}, {"components", {{"point_light", json::object()}}}}})},
                                        {"removed", json::array({"7e10aa02"})}}}});
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ((*r)["path"], "assets/units/elite.prefab.json");
    EXPECT_EQ((*r)["base"]["guid"], g(1));
    EXPECT_EQ((*r)["guid"].get<std::string>().size(), 32U);
    EXPECT_TRUE(f.p.exists("assets/units/elite.prefab.json"));
    EXPECT_TRUE(f.p.exists("assets/units/elite.prefab.json.meta"));
    EXPECT_NE(f.p.read("assets/units/elite.prefab.json.meta").find("\"kind\": \"prefab\""), std::string::npos);
    EXPECT_NE(f.p.read("assets/units/elite.prefab.json").find(g(1)), std::string::npos) << "the base is stored by GUID";
    auto read = prefab_read_call(f.p.path(), json{{"prefab", (*r)["guid"].get<std::string>().insert(0, "guid:")}, {"resolved", true}});
    ASSERT_TRUE(read.has_value()) << read.error().message;
    EXPECT_EQ((*read)["resolved"]["node_count"], 2) << "the body was removed, the star added";
    EXPECT_EQ((*read)["resolved"]["nodes"][0]["name"], "Elite");
    EXPECT_EQ((*read)["resolved"]["nodes"][0]["components"]["point_light"]["radius"], 9);
    // A variant of the variant.
    auto chain = prefab_create_variant_call(f.p.path(), json{{"base", "guid:" + (*r)["guid"].get<std::string>()}, {"path", "assets/units/elite2.prefab.json"}});
    ASSERT_TRUE(chain.has_value()) << chain.error().message;
    auto chained = prefab_read_call(f.p.path(), json{{"prefab", "assets/units/elite2.prefab.json"}});
    ASSERT_TRUE(chained.has_value());
    EXPECT_EQ((*chained)["chain"].size(), 3U);
}

TEST(PrefabApi, CreateVariantWritesNothingForAPatchThatDoesNotApply) {
    Project f;
    const auto create = [&](const json& overrides, const std::string& path = "assets/units/x.prefab.json") {
        return prefab_create_variant_call(f.p.path(), json{{"base", "assets/units/unit.prefab.json"}, {"path", path}, {"overrides", overrides}});
    };
    const auto expect_refused = [&](const json& overrides, const std::string& needle) {
        auto r = create(overrides);
        ASSERT_FALSE(r.has_value()) << overrides.dump();
        EXPECT_EQ(r.error().kind, engine::asset_db::ApiError::Kind::invalid_params);
        EXPECT_NE(r.error().message.find(needle), std::string::npos) << r.error().message;
        EXPECT_FALSE(f.p.exists("assets/units/x.prefab.json")) << "nothing written";
        EXPECT_FALSE(f.p.exists("assets/units/x.prefab.json.meta"));
    };
    expect_refused({{"overrides", {{"7e10aa02", {{"parent", "7e10aa02"}}}}}}, "own subtree");
    expect_refused({{"added", json::array({{{"id", "7e10aa02"}, {"parent", ""}, {"name", "x"}}})}}, "7e10aa02");
    expect_refused({{"added", json::array({{{"id", "11ee00b1"}, {"parent", "ffffffff"}, {"name", "x"}}})}}, "ffffffff");
    expect_refused({{"overrides", {{"", {{"set", {{"warp_drive", json::object()}}}}}}}}, "warp_drive");
    expect_refused({{"overrides", {{"bad path", json::object()}}}}, "not a node path");
    expect_refused({{"added", json::array({{{"id", "11ee00b1"}, {"parent", ""}, {"name", "x"}, {"components", {{"point_light", {{"radius", "huge"}}}}}}})}}, "point_light");
    expect_refused({{"nope", 1}}, "known:");
    // Argument errors.
    EXPECT_FALSE(prefab_create_variant_call(f.p.path(), json{{"path", "assets/units/x.prefab.json"}}).has_value()) << "base is required";
    EXPECT_FALSE(prefab_create_variant_call(f.p.path(), json{{"base", "assets/units/unit.prefab.json"}}).has_value()) << "path is required";
    EXPECT_FALSE(prefab_create_variant_call(f.p.path(), json{{"base", "assets/units/unit.prefab.json"}, {"path", "assets/units/x.json"}}).has_value()) << "must be .prefab.json";
    EXPECT_FALSE(prefab_create_variant_call(f.p.path(), json{{"base", "assets/units/unit.prefab.json"}, {"path", "assets/units/unit.prefab.json"}}).has_value()) << "exists";
    EXPECT_FALSE(prefab_create_variant_call(f.p.path(), json{{"base", "assets/units/unit.prefab.json"}, {"path", "../x.prefab.json"}}).has_value());
    auto outside = prefab_create_variant_call(f.p.path(), json{{"base", "assets/units/unit.prefab.json"}, {"path", "elsewhere/x.prefab.json"}});
    EXPECT_FALSE(outside.has_value()) << "outside the asset roots";
    EXPECT_FALSE(f.p.exists("elsewhere/x.prefab.json")) << "no file without its meta";
    auto no_base = prefab_create_variant_call(f.p.path(), json{{"base", "assets/units/none.prefab.json"}, {"path", "assets/units/x.prefab.json"}});
    ASSERT_FALSE(no_base.has_value());
    EXPECT_EQ(no_base.error().kind, engine::asset_db::ApiError::Kind::not_found);
}

} // namespace
