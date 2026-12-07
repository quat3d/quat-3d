// `assets.index` (docs/design/asset-db.md D9, §4.3): the record file a package
// carries instead of `.meta` files, and the defensive parse of it.

#include <algorithm>
#include <string>
#include <string_view>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "asset_db_support.hpp"
#include "engine/asset_db/asset_database.hpp"
#include "engine/asset_db/asset_index_file.hpp"
#include "engine/core/xxhash64.hpp"
#include "support/expect_ok.hpp"

namespace {

using namespace engine::asset_db;
using engine::asset::AssetKind;
using nlohmann::json;
using quat::test::guid_n;

[[nodiscard]] std::span<const std::byte> as_bytes(const std::string& s) {
    return std::as_bytes(std::span<const char>(s.data(), s.size()));
}

// A well-formed file around an arbitrary body: the hash is right, so only the
// schema checks can refuse it.
[[nodiscard]] std::string file_around(const std::string& body) {
    const std::uint64_t h = engine::core::xxhash64(as_bytes(body));
    std::string         hex(16, '0');
    for (std::size_t i = 0; i < 16; ++i) hex[i] = "0123456789abcdef"[(h >> (60U - 4U * i)) & 0xFU];
    return body + "\n#xxh64 " + hex + "\n";
}

[[nodiscard]] json record(std::uint64_t n, const std::string& path, const std::string& kind = "texture") {
    return json{{"guid", guid_to_string(guid_n(n))}, {"path", path}, {"kind", kind}, {"import", "0000000000000000"}};
}

[[nodiscard]] std::string body_of(const std::vector<json>& records, int format = 1) {
    json list = json::array();
    for (const json& r : records) list.push_back(r);
    return json{{"format", format}, {"assets", list}}.dump();
}

[[nodiscard]] std::vector<PackagedAsset> sample() {
    return {{guid_n(3), "assets/b/crate.glb", {AssetKind::model, false}, 0},
            {guid_n(1), "assets/a.png", {AssetKind::texture, false}, 0},
            {guid_n(2), "assets/terrain/grass", {AssetKind::other, true}, 0},
            {guid_n(4), "assets/data/units.json", {AssetKind::data, false}, 0x1234abcd5678ef01ULL}};
}

TEST(AssetIndexFile, RoundTripsSortedAndStable) {
    const std::string text = serialize_asset_index(sample());
    auto              back = parse_asset_index(as_bytes(text));
    ASSERT_OK(back);
    ASSERT_EQ(back->size(), 4U);
    EXPECT_EQ((*back)[0].path, "assets/a.png") << "sorted by path whatever the order given";
    std::vector<PackagedAsset> expected = sample();
    std::sort(expected.begin(), expected.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
    EXPECT_EQ(*back, expected);
    EXPECT_EQ(serialize_asset_index(*back), text) << "byte-identical on a second write";
    // Golden: the format is a contract between quat-pack and the player.
    EXPECT_EQ(engine::core::xxhash64(as_bytes(text)), 0xAA7CF55451961D21ULL) << text;
}

TEST(AssetIndexFile, ImportHashIsZeroForDefaultsAndStableOtherwise) {
    EXPECT_EQ(import_settings_hash(json::object()), 0U);
    EXPECT_EQ(import_settings_hash(json(nullptr)), 0U);
    const json a = {{"lods", 3}, {"simplify", 0.5}};
    EXPECT_NE(import_settings_hash(a), 0U);
    EXPECT_EQ(import_settings_hash(a), import_settings_hash(json{{"simplify", 0.5}, {"lods", 3}})) << "key order does not matter";
    EXPECT_NE(import_settings_hash(a), import_settings_hash(json{{"lods", 4}}));
}

TEST(AssetIndexFile, RefusesTruncatedCorruptAndEditedFiles) {
    const std::string text = serialize_asset_index(sample());
    for (const std::size_t cut : {std::size_t{0}, std::size_t{10}, text.size() / 2, text.size() - 5}) {
        EXPECT_FALSE(parse_asset_index(as_bytes(text.substr(0, cut))).has_value()) << "cut at " << cut;
    }
    std::string flipped = text;
    flipped[text.find("crate")] = 'C';
    auto corrupt = parse_asset_index(as_bytes(flipped));
    ASSERT_FALSE(corrupt.has_value());
    EXPECT_NE(corrupt.error().message.find("hash"), std::string::npos) << corrupt.error().message;
    EXPECT_FALSE(parse_asset_index(as_bytes(text + "x")).has_value());
    EXPECT_FALSE(parse_asset_index({}).has_value());
}

TEST(AssetIndexFile, RefusesWhatTheSchemaForbidsEvenWithAValidHash) {
    const auto refused = [](const std::string& body, std::string_view why) {
        EXPECT_FALSE(parse_asset_index(as_bytes(file_around(body))).has_value()) << why;
    };
    refused("not json", "not JSON");
    refused(body_of({record(1, "assets/a.png")}, 2), "a newer format");
    refused(body_of({record(1, "assets/a.png")}, 0), "format 0");
    refused(R"({"assets":[]})", "no format");
    refused(R"({"format":1})", "no assets");
    refused(R"({"format":1,"assets":{}})", "assets not an array");
    refused(R"({"format":1,"assets":[],"extra":1})", "an unknown key");
    // Records.
    json bad_guid = record(1, "assets/a.png");
    bad_guid["guid"] = "XYZ";
    refused(body_of({bad_guid}), "bad guid");
    json upper = record(1, "assets/a.png");
    upper["guid"] = "0000000000000000A5A5000000000001";
    refused(body_of({upper}), "uppercase guid");
    json unknown_kind = record(1, "assets/a.png", "mesh");
    refused(body_of({unknown_kind}), "unknown kind");
    refused(body_of({record(1, "assets/a.png", "other")}), "kind other");
    json bad_import = record(1, "assets/a.png");
    bad_import["import"] = "12";
    refused(body_of({bad_import}), "short import hash");
    json extra = record(1, "assets/a.png");
    extra["colour"] = 1;
    refused(body_of({extra}), "unknown record key");
    for (const char* path : {"../a.png", "/abs.png", "assets//a.png", "assets/./a.png", "assets\\a.png", "assets/.hidden/a.png",
                             "assets/a.png.meta", "", "C:/a.png"}) {
        refused(body_of({record(1, path)}), path);
    }
    // Order, duplicates and case collisions.
    refused(body_of({record(1, "assets/b.png"), record(2, "assets/a.png")}), "unsorted");
    refused(body_of({record(1, "assets/a.png"), record(2, "assets/a.png")}), "repeated path");
    refused(body_of({record(1, "assets/a.png"), record(1, "assets/b.png")}), "repeated guid");
    refused(body_of({record(1, "assets/A.png"), record(2, "assets/a.png")}), "case-only collision");
    // Nesting.
    refused(R"({"format":1,"assets":[)" + std::string(5000, '[') + "]}", "deep nesting");
}

TEST(AssetIndexFile, AdoptBuildsTheDatabaseWithoutAScan) {
    AssetDatabase db("/nonexistent/project/root");
    db.adopt(sample());
    EXPECT_EQ(db.snapshot()->size(), 4U);
    EXPECT_EQ(db.guid_of("assets/a.png"), guid_n(1));
    EXPECT_EQ(db.path_of(guid_n(3)), "assets/b/crate.glb");
    EXPECT_TRUE(db.snapshot()->find_path("assets/terrain/grass")->type.folder);
    const Resolution r = db.resolve({guid_n(1), "assets/old/a.png"});
    EXPECT_EQ(r.state, Resolution::State::stale_hint);
    EXPECT_EQ(r.path, "assets/a.png");
    EXPECT_EQ(db.resolve({guid_n(99), "assets/none.png"}).state, Resolution::State::missing);
}

} // namespace
