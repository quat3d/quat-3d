// The `.meta` format (docs/design/asset-db.md §4.1) and GUIDs: what parses, and
// every way a file on disk can be wrong.

#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_meta.hpp"
#include "engine/asset_db/meta_layout.hpp"
#include "support/expect_ok.hpp"

namespace {

using engine::asset::AssetKind;
using namespace engine::asset_db;

constexpr AssetType k_model{AssetKind::model, false};

std::expected<AssetMeta, engine::core::Error> parse(std::string_view text, AssetType expected = k_model) {
    return parse_meta(std::as_bytes(std::span<const char>(text.data(), text.size())), expected);
}

const std::string k_good_guid = "5f0c3e9a4b7d4c2e8a1d6b93f27e40c1";

std::string meta_with(const std::string& body) { return "{\"format\":1," + body + "}"; }

TEST(AssetMeta, ParsesTheDocumentedExample) {
    auto m = parse(R"({"format":1,"guid":"5f0c3e9a4b7d4c2e8a1d6b93f27e40c1","kind":"model",
                       "import":{"simplify":0.5,"lods":3}})");
    ASSERT_OK(m);
    EXPECT_EQ(guid_to_string(m->guid), k_good_guid);
    EXPECT_EQ(m->type, k_model);
    EXPECT_EQ(m->import["lods"], 3);
}

TEST(AssetMeta, ImportDefaultsToEmpty) {
    auto m = parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"model")"));
    ASSERT_OK(m);
    EXPECT_TRUE(m->import.empty());
}

TEST(AssetMeta, SerializeRoundTripsAndIsStable) {
    AssetMeta meta;
    meta.guid = *guid_from_string(k_good_guid);
    meta.type = k_model;
    meta.import = nlohmann::json{{"simplify", 0.5}, {"lods", 3}};
    const std::string text = serialize_meta(meta);
    auto              back = parse(text);
    ASSERT_OK(back);
    EXPECT_EQ(back->guid, meta.guid);
    EXPECT_EQ(back->import, meta.import);
    EXPECT_EQ(serialize_meta(*back), text);
    EXPECT_TRUE(text.starts_with("{\n  \"format\": 1,\n  \"guid\": \""));
    EXPECT_TRUE(text.ends_with("}\n"));
    meta.import = nlohmann::json::object();
    EXPECT_NE(serialize_meta(meta).find("\"import\": {}"), std::string::npos);
}

TEST(AssetMeta, RefusesTruncatedAndNonJsonText) {
    const std::string whole = meta_with(R"("guid":")" + k_good_guid + R"(","kind":"model")");
    for (std::size_t cut : {std::size_t{0}, std::size_t{1}, whole.size() / 2, whole.size() - 1}) {
        EXPECT_FALSE(parse(whole.substr(0, cut)).has_value()) << "cut at " << cut;
    }
    EXPECT_FALSE(parse("not json").has_value());
    EXPECT_FALSE(parse("[1,2]").has_value());
}

TEST(AssetMeta, RefusesBadGuids) {
    for (const std::string& bad :
         {std::string("5f0c3e9a4b7d4c2e8a1d6b93f27e40c"),   // 31 digits
          std::string("5f0c3e9a4b7d4c2e8a1d6b93f27e40c1a"), // 33
          std::string("5F0C3E9A4B7D4C2E8A1D6B93F27E40C1"),   // uppercase: one spelling per asset
          std::string("5f0c3e9a4b7d4c2e8a1d6b93f27e40cz"),
          std::string("00000000000000000000000000000000"), // null
          std::string("")}) {
        auto m = parse(meta_with(R"("guid":")" + bad + R"(","kind":"model")"));
        ASSERT_FALSE(m.has_value()) << bad;
        EXPECT_NE(m.error().message.find("guid"), std::string::npos) << m.error().message;
    }
    EXPECT_FALSE(parse(meta_with(R"("guid":7,"kind":"model")")).has_value());
}

TEST(AssetMeta, RefusesUnknownMissingAndNewerFormatKeys) {
    auto unknown = parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"model","colour":"red")"));
    ASSERT_FALSE(unknown.has_value());
    EXPECT_NE(unknown.error().message.find("colour"), std::string::npos) << unknown.error().message;
    EXPECT_FALSE(parse(R"({"guid":")" + k_good_guid + R"(","kind":"model"})").has_value()) << "format is required";
    EXPECT_FALSE(parse(R"({"format":1,"kind":"model"})").has_value());
    EXPECT_FALSE(parse(R"({"format":1,"guid":")" + k_good_guid + R"("})").has_value());
    auto newer = parse(R"({"format":2,"guid":")" + k_good_guid + R"(","kind":"model"})");
    ASSERT_FALSE(newer.has_value());
    EXPECT_NE(newer.error().message.find("newer"), std::string::npos) << newer.error().message;
    EXPECT_FALSE(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"model","import":[])")).has_value());
}

TEST(AssetMeta, KindMustMatchTheExtension) {
    const std::string tex = meta_with(R"("guid":")" + k_good_guid + R"(","kind":"texture")");
    auto              m = parse(tex);
    ASSERT_FALSE(m.has_value());
    EXPECT_NE(m.error().message.find("does not match"), std::string::npos) << m.error().message;
    EXPECT_FALSE(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"bogus")")).has_value());
    EXPECT_FALSE(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"other")")).has_value());
    // The two content-checked pairs and folders.
    EXPECT_OK(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"animation")"), k_model));
    EXPECT_OK(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"scene")"), AssetType{AssetKind::data, false}));
    EXPECT_FALSE(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"data")"), AssetType{AssetKind::scene, false}).has_value());
    EXPECT_OK(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"folder")"), AssetType{AssetKind::other, true}));
    EXPECT_FALSE(parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"folder")"), k_model).has_value());
}

TEST(AssetMeta, RefusesOversizeText) {
    std::string big = meta_with(R"("guid":")" + k_good_guid + R"(","kind":"model","import":{"x":")");
    big += std::string(k_meta_max_bytes, 'a') + "\"}}";
    auto m = parse(big);
    ASSERT_FALSE(m.has_value());
    EXPECT_NE(m.error().message.find("larger"), std::string::npos) << m.error().message;
}

TEST(AssetMeta, RefusesDeeplyNestedImport) {
    const std::string head = R"({"format":1,"guid":")" + k_good_guid + R"(","kind":"model","import":)";
    const auto        nest = [](std::size_t n) { return R"({"a":)" + std::string(n, '[') + std::string(n, ']') + "}"; };
    // Within the cap the nesting is not the problem: the schema is ('a' is no model setting).
    auto within = parse(head + nest(20) + "}");
    ASSERT_FALSE(within.has_value());
    EXPECT_EQ(within.error().message.find("nested deeper"), std::string::npos) << within.error().message;
    auto deep = parse(head + nest(k_meta_max_depth + 1) + "}");
    EXPECT_FALSE(deep.has_value());
    // 30 000 levels fit in 64 KiB: the cap must hold before anything recurses.
    auto hostile = parse(head + nest(30'000) + "}");
    ASSERT_FALSE(hostile.has_value());
    EXPECT_NE(hostile.error().message.find("nested deeper"), std::string::npos) << hostile.error().message;
    // Brackets inside strings do not count towards the depth (the value is then a schema error, not a nesting one).
    auto in_string = parse(meta_with(R"("guid":")" + k_good_guid + R"(","kind":"model","import":{"colliders":")" +
                                     std::string(100, '[') + R"("})"));
    ASSERT_FALSE(in_string.has_value());
    EXPECT_EQ(in_string.error().message.find("nested deeper"), std::string::npos) << in_string.error().message;
}

TEST(AssetGuid, RoundTripsAndRandomGuidsDiffer) {
    const Guid g{0x0123456789abcdefULL, 0xfedcba9876543210ULL};
    EXPECT_EQ(guid_to_string(g), "0123456789abcdeffedcba9876543210");
    EXPECT_EQ(guid_from_string("0123456789abcdeffedcba9876543210"), g);
    EXPECT_FALSE(guid_from_string("0123456789ABCDEFFEDCBA9876543210").has_value());
    EXPECT_EQ(guid_from_string("0123456789ABCDEFFEDCBA9876543210", true), g);
    const Guid a = random_guid();
    const Guid b = random_guid();
    EXPECT_FALSE(a.is_null());
    EXPECT_NE(a, b);
    EXPECT_EQ(guid_to_string(a).size(), 32U);
}

TEST(MetaLayout, MetaPathsAndFolderPredicate) {
    EXPECT_EQ(meta_path_for("assets/meshes/crate.glb"), "assets/meshes/crate.glb.meta");
    EXPECT_TRUE(is_meta_path("assets/a.png.meta"));
    EXPECT_FALSE(is_meta_path("assets/.meta")); // a hidden file named .meta
    EXPECT_FALSE(is_meta_path("assets/a.png"));
    EXPECT_EQ(asset_path_of_meta("assets/a.png.meta"), "assets/a.png");
    EXPECT_TRUE(is_asset_folder("assets/terrain/grass", [](std::string_view p) { return p == "assets/terrain/grass.meta"; }));
    EXPECT_FALSE(is_asset_folder("assets/terrain", [](std::string_view) { return false; }));
    EXPECT_TRUE(is_hidden_path("assets/.git/x"));
    EXPECT_TRUE(is_hidden_path(".quat/assetdb.cache"));
    EXPECT_FALSE(is_hidden_path("assets/a.b/c"));
}

TEST(MetaLayout, NormalisesRequestPaths) {
    EXPECT_EQ(normalize_asset_path("assets\\meshes\\crate.glb").value(), "assets/meshes/crate.glb");
    EXPECT_EQ(normalize_asset_path("./assets//meshes/../meshes/crate.glb").value(), "assets/meshes/crate.glb");
    for (const char* bad : {"", "/etc/passwd", "../x", "a/../../x", "C:\\x", "a:b", "."}) {
        EXPECT_FALSE(normalize_asset_path(bad).has_value()) << bad;
    }
    EXPECT_FALSE(normalize_asset_path(std::string_view("a\0b", 3)).has_value());
    EXPECT_EQ(path_key("Assets/A.PNG"), path_key("assets/a.png"));
}

} // namespace
