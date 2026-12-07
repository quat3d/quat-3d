// The cook stamp (ROADMAP E2.4): what a cooked model depended on, and the
// uncooked / cooked / stale decision.

#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "engine/asset_db/cook_stamp.hpp"
#include "engine/asset_db/import_settings.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

using namespace engine::asset_db;
using engine::asset::AssetKind;
using nlohmann::json;

constexpr AssetType k_model{AssetKind::model, false};

[[nodiscard]] json settings(const json& import = json::object()) { return effective_import(k_model, import); }

struct Fixture {
    quat::test::TempProject p{"quat_cookstamp"};
    Fixture() {
        p.write("assets/m.gltf", R"({"asset":{"version":"2.0"},"buffers":[{"uri":"m.bin","byteLength":4},{"uri":"data:application/octet-stream;base64,AAAA","byteLength":3}],"images":[{"uri":"tex/a.png"}]})");
        p.write("assets/m.bin", "0123");
        p.write("assets/tex/a.png", "png");
    }
    [[nodiscard]] std::string stamp(const json& s = json::object(), const json& extra = nullptr) const {
        auto text = model_cook_stamp(p.path(), "assets/m.gltf", settings(s), extra);
        EXPECT_TRUE(text.has_value()) << (text ? "" : text.error().message);
        return text.value_or("");
    }
};

TEST(CookStamp, ListsTheCookVersionTheSourceItsFilesAndTheSettings) {
    Fixture           f;
    const std::string s = f.stamp({{"lods", 3}});
    EXPECT_NE(s.find("cook_version " + std::to_string(k_model_cook_version)), std::string::npos) << s;
    EXPECT_NE(s.find("source assets/m.gltf "), std::string::npos) << s;
    EXPECT_NE(s.find("file assets/m.bin "), std::string::npos) << s;
    EXPECT_NE(s.find("file assets/tex/a.png "), std::string::npos) << s;
    EXPECT_EQ(s.find("data:"), std::string::npos) << "embedded data is part of the source";
    EXPECT_NE(s.find("\"lods\":3"), std::string::npos) << s;
    EXPECT_EQ(f.stamp({{"lods", 3}}), s) << "deterministic";
}

TEST(CookStamp, ChangesWithTheSettingsTheSourceAndTheFilesItNames) {
    Fixture           f;
    const std::string base = f.stamp();
    EXPECT_NE(f.stamp({{"lods", 2}}), base);
    EXPECT_NE(f.stamp({{"scale", 2}}), base);
    EXPECT_NE(f.stamp({{"colliders", "mesh"}}), base) << "colliders count even though the cook ignores them";
    EXPECT_EQ(f.stamp({{"lods", 1}}), base) << "a default spelled out is the same settings";
    EXPECT_NE(f.stamp(json::object(), json::array({"--no-mips"})), base);
    f.p.write("assets/m.bin", "0124");
    EXPECT_NE(f.stamp(), base) << "an external buffer";
    const std::string with_bin = f.stamp();
    f.p.write("assets/tex/a.png", "PNG");
    EXPECT_NE(f.stamp(), with_bin) << "an external image";
    f.p.write("assets/m.gltf", R"({"asset":{"version":"2.1"}})");
    EXPECT_NE(f.stamp(), with_bin) << "the source itself";
}

TEST(CookStamp, StateIsUncookedCookedOrStale) {
    Fixture           f;
    const auto        out = cooked_path(f.p.path(), "assets/m.gltf");
    const std::string stamp = f.stamp();
    EXPECT_EQ(out, f.p.path() / "cooked" / "assets" / "m.gltf");
    EXPECT_EQ(cook_state(out, stamp), CookState::uncooked);
    f.p.write("cooked/assets/m.gltf", "cooked");
    EXPECT_EQ(cook_state(out, stamp), CookState::stale) << "a cooked file without a stamp";
    ASSERT_OK(write_cook_stamp(out, stamp));
    EXPECT_EQ(cook_state(out, stamp), CookState::cooked);
    EXPECT_EQ(cook_state(out, f.stamp({{"lods", 4}})), CookState::stale) << "the settings changed";
    f.p.write("assets/m.bin", "9999");
    EXPECT_EQ(cook_state(out, f.stamp()), CookState::stale) << "a file the model names changed";
    EXPECT_EQ(to_string(CookState::stale), "stale");
    EXPECT_EQ(to_string(CookState::cooked), "cooked");
    EXPECT_EQ(to_string(CookState::uncooked), "uncooked");
}

TEST(CookStamp, RefusesAnEscapingOrMissingSource) {
    Fixture f;
    EXPECT_FALSE(model_cook_stamp(f.p.path(), "../x.gltf", settings()).has_value());
    EXPECT_FALSE(model_cook_stamp(f.p.path(), "assets/none.gltf", settings()).has_value());
    // A named file that is missing is recorded as missing, so adding it makes the cook stale.
    f.p.write("assets/n.gltf", R"({"buffers":[{"uri":"gone.bin"}]})");
    auto stamp = model_cook_stamp(f.p.path(), "assets/n.gltf", settings());
    ASSERT_TRUE(stamp.has_value());
    EXPECT_NE(stamp->find("file assets/gone.bin missing"), std::string::npos) << *stamp;
}

} // namespace
