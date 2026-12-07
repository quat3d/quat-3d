// Import settings in the cooker (ROADMAP E2.4): .meta settings overlaid with
// flags, applied to CookOptions; scale and up_axis re-root the scene; the stamp
// and `check` agree with what quat-cook writes.

#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/asset_db/cook_stamp.hpp"
#include "engine/cook/gltf_cooker.hpp"
#include "engine/cook/model_import.hpp"
#include "support/expect_ok.hpp"
#include "support/temp_project.hpp"

namespace {

namespace fs = std::filesystem;
using engine::asset_db::CookState;
using nlohmann::json;

// One triangle, its buffer inline; node 0 holds the mesh.
constexpr const char* k_triangle =
    R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"tri","mesh":0}],)"
    R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],)"
    R"("buffers":[{"byteLength":44,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIAAAA="}],)"
    R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],)"
    R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
    R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}]})";

[[nodiscard]] json read_json(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return json::parse(text, nullptr, false);
}

TEST(ModelImport, TheStoredSettingsComeFromTheMetaAndDefaultToNothing) {
    quat::test::TempProject p("quat_modelimport");
    p.write("assets/m.gltf", k_triangle);
    auto none = engine::cook::read_stored_import(p.path(), "assets/m.gltf");
    ASSERT_TRUE(none.has_value());
    EXPECT_EQ(*none, json::object()) << "no meta: the defaults";
    p.write("assets/m.gltf.meta",
            R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"lods":3,"up_axis":"z"}})");
    auto stored = engine::cook::read_stored_import(p.path(), "assets/m.gltf");
    ASSERT_TRUE(stored.has_value()) << stored.error().message;
    EXPECT_EQ(*stored, (json{{"lods", 3}, {"up_axis", "z"}}));
    p.write("assets/m.gltf.meta",
            R"({"format":1,"guid":"000000000000a5a50000000000000001","kind":"model","import":{"lod":3}})");
    auto bad = engine::cook::read_stored_import(p.path(), "assets/m.gltf");
    ASSERT_FALSE(bad.has_value());
    EXPECT_NE(bad.error().message.find("assets/m.gltf.meta"), std::string::npos) << bad.error().message;
    EXPECT_NE(bad.error().message.find("lods"), std::string::npos) << "names the known keys: " << bad.error().message;
}

TEST(ModelImport, AFlagOverridesAStoredSettingAndSaysSo) {
    std::vector<std::string> overridden;
    auto                     r = engine::cook::overlay_model_import(json{{"lods", 3}, {"simplify", 0.5}},
                                                                    json{{"lods", 2}, {"simplify", 0.5}, {"blend_to_mask", 0.4}},
                                                                    "assets/m.glb.meta", overridden);
    ASSERT_TRUE(r.has_value()) << r.error().message;
    EXPECT_EQ(r->import.lods, 2) << "the flag wins";
    EXPECT_FLOAT_EQ(r->import.simplify, 0.5F);
    ASSERT_TRUE(r->import.blend_to_mask.has_value());
    EXPECT_FLOAT_EQ(*r->import.blend_to_mask, 0.4F);
    ASSERT_EQ(overridden.size(), 1U) << "only a flag that changes a stored value is logged (not the same value, not an unset one)";
    EXPECT_NE(overridden[0].find("--lods 2"), std::string::npos) << overridden[0];
    EXPECT_NE(overridden[0].find("import.lods 3"), std::string::npos) << overridden[0];
    EXPECT_NE(overridden[0].find("assets/m.glb.meta"), std::string::npos) << overridden[0];
    EXPECT_EQ(r->settings["lods"], 2);
    EXPECT_EQ(r->settings["colliders"], "none");
    // A float flag equals the same number stored: --lod-ratio 0.3 is not an override of a stored 0.3.
    overridden.clear();
    auto same = engine::cook::overlay_model_import(json{{"lod_ratio", {0.3, 0.2}}, {"simplify", 0.3}},
                                                   json{{"lod_ratio", {0.3F, 0.2F}}, {"simplify", 0.3F}}, "m.meta", overridden);
    ASSERT_TRUE(same.has_value()) << same.error().message;
    EXPECT_TRUE(overridden.empty()) << overridden[0];
    // A flag value outside the schema is an error, like a stored one.
    overridden.clear();
    EXPECT_FALSE(engine::cook::overlay_model_import(json::object(), json{{"lods", 9}}, "x.meta", overridden).has_value());
}

TEST(ModelImport, ApplyingTheImportSetsTheCookOptions) {
    engine::asset_db::ModelImport import;
    import.scale = 0.01F;
    import.up_axis = engine::asset_db::UpAxis::z;
    import.simplify = 0.5F;
    import.lods = 3;
    import.lod_ratio = {0.6F, 0.3F, 0.1F};
    import.blend_to_mask = 0.25F;
    engine::cook::CookOptions o;
    o.meshes.position_bits = 12; // other options are kept
    engine::cook::apply_model_import(import, o);
    EXPECT_FLOAT_EQ(o.scene.scale, 0.01F);
    EXPECT_TRUE(o.scene.z_up);
    EXPECT_FLOAT_EQ(o.meshes.simplify_ratio, 0.5F);
    EXPECT_EQ(o.meshes.lod_count, 3U);
    EXPECT_FLOAT_EQ(o.meshes.lod_ratio[1], 0.6F);
    EXPECT_FLOAT_EQ(o.meshes.lod_ratio[2], 0.3F);
    EXPECT_FLOAT_EQ(o.meshes.lod_ratio[3], 0.1F);
    ASSERT_TRUE(o.materials.blend_to_mask_cutoff.has_value());
    EXPECT_FLOAT_EQ(*o.materials.blend_to_mask_cutoff, 0.25F);
    EXPECT_EQ(o.meshes.position_bits, 12);
    // The defaults change nothing: the same options as a cook without settings.
    engine::cook::CookOptions plain;
    engine::cook::CookOptions defaulted;
    engine::cook::apply_model_import(engine::asset_db::ModelImport{}, defaulted);
    EXPECT_EQ(defaulted.meshes.lod_count, plain.meshes.lod_count);
    EXPECT_EQ(defaulted.meshes.lod_ratio, plain.meshes.lod_ratio);
    EXPECT_EQ(defaulted.meshes.simplify_ratio, plain.meshes.simplify_ratio);
    EXPECT_FALSE(defaulted.materials.blend_to_mask_cutoff.has_value());
    EXPECT_TRUE(defaulted.scene.identity());
}

TEST(ModelImport, ScaleAndUpAxisPutTheSceneUnderOneTransformNode) {
    quat::test::TempProject p("quat_modelimport_cook");
    p.write("assets/m.gltf", k_triangle);
    engine::cook::CookOptions o;
    o.textures.threads = 1;
    o.scene.scale = 2.0F;
    o.scene.z_up = true;
    ASSERT_OK(engine::cook::cook_gltf(p.path() / "assets/m.gltf", p.path() / "out.gltf", o));
    const json doc = read_json(p.path() / "out.gltf");
    ASSERT_TRUE(doc.is_object());
    ASSERT_EQ(doc["scenes"][0]["nodes"].size(), 1U);
    const json& root = doc["nodes"][doc["scenes"][0]["nodes"][0].get<std::size_t>()];
    EXPECT_EQ(root["name"], "import_root");
    EXPECT_EQ(root["scale"], (json{2.0, 2.0, 2.0}));
    ASSERT_TRUE(root.contains("rotation"));
    EXPECT_NEAR(root["rotation"][0].get<double>(), -0.7071068, 1e-6) << "-90 degrees about X";
    EXPECT_NEAR(root["rotation"][3].get<double>(), 0.7071068, 1e-6);
    ASSERT_EQ(root["children"].size(), 1U);
    EXPECT_EQ(doc["nodes"][root["children"][0].get<std::size_t>()]["name"], "tri");
    // The identity leaves the node tree alone.
    ASSERT_OK(engine::cook::cook_gltf(p.path() / "assets/m.gltf", p.path() / "plain.gltf", {}));
    const json plain = read_json(p.path() / "plain.gltf");
    ASSERT_EQ(plain["nodes"].size(), 1U);
    EXPECT_EQ(plain["nodes"][0]["name"], "tri");
    // A scale alone keeps the model upright.
    engine::cook::CookOptions scaled;
    scaled.textures.threads = 1;
    scaled.scene.scale = 0.5F;
    ASSERT_OK(engine::cook::cook_gltf(p.path() / "assets/m.gltf", p.path() / "scaled.gltf", scaled));
    const json s = read_json(p.path() / "scaled.gltf");
    const json& sroot = s["nodes"][s["scenes"][0]["nodes"][0].get<std::size_t>()];
    EXPECT_EQ(sroot["scale"], (json{0.5, 0.5, 0.5}));
    EXPECT_FALSE(sroot.contains("rotation"));
}

TEST(ModelImport, ScenesThatShareARootCannotBeRerooted) {
    quat::test::TempProject p("quat_modelimport_shared");
    std::string             text = k_triangle;
    const std::string       one = R"("scenes":[{"nodes":[0]}])";
    text.replace(text.find(one), one.size(), R"("scenes":[{"nodes":[0]},{"nodes":[0]}])");
    p.write("assets/m.gltf", text);
    engine::cook::CookOptions o;
    o.scene.scale = 2.0F;
    auto r = engine::cook::cook_gltf(p.path() / "assets/m.gltf", p.path() / "out.gltf", o);
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().message.find("share root"), std::string::npos) << r.error().message;
}

TEST(ModelImport, CheckReportsCookedStaleAndUncookedModels) {
    quat::test::TempProject p("quat_modelimport_check");
    p.write("assets/a.gltf", k_triangle);
    p.write("assets/b.gltf", k_triangle);
    p.write("assets/c.gltf", k_triangle);
    for (const char* name : {"a", "b"}) {
        const std::string rel = std::string("assets/") + name + ".gltf";
        auto              stamp = engine::asset_db::model_cook_stamp(
            p.path(), rel, engine::asset_db::effective_import(engine::asset_db::AssetType{engine::asset::AssetKind::model, false}, json::object()));
        ASSERT_TRUE(stamp.has_value());
        p.write("cooked/" + rel, "cooked");
        ASSERT_OK(engine::asset_db::write_cook_stamp(engine::asset_db::cooked_path(p.path(), rel), *stamp));
    }
    auto all = engine::cook::check_cooked_models(p.path());
    ASSERT_TRUE(all.has_value()) << all.error().message;
    ASSERT_EQ(all->size(), 2U) << "only models with a cooked file are listed";
    EXPECT_EQ((*all)[0].path, "assets/a.gltf");
    EXPECT_EQ((*all)[0].state, CookState::cooked);
    EXPECT_EQ((*all)[1].state, CookState::cooked);
    // A setting change in b's meta, and an edit of a's source.
    p.write("assets/b.gltf.meta",
            R"({"format":1,"guid":"000000000000a5a50000000000000002","kind":"model","import":{"lods":2}})");
    p.write("assets/a.gltf", std::string(k_triangle) + " ");
    auto after = engine::cook::check_cooked_models(p.path());
    ASSERT_TRUE(after.has_value());
    ASSERT_EQ(after->size(), 2U);
    EXPECT_EQ((*after)[0].state, CookState::stale);
    EXPECT_FALSE((*after)[0].reason.empty());
    EXPECT_EQ((*after)[1].state, CookState::stale);
    auto one = engine::cook::check_cooked_model(p.path(), "assets/c.gltf");
    ASSERT_TRUE(one.has_value());
    EXPECT_EQ(one->state, CookState::uncooked);
    // An invalid meta is reported, not a crash.
    p.write("assets/b.gltf.meta",
            R"({"format":1,"guid":"000000000000a5a50000000000000002","kind":"model","import":{"nope":1}})");
    auto invalid = engine::cook::check_cooked_models(p.path());
    ASSERT_TRUE(invalid.has_value());
    EXPECT_EQ((*invalid)[1].state, CookState::stale);
    EXPECT_NE((*invalid)[1].reason.find("nope"), std::string::npos) << (*invalid)[1].reason;
}

} // namespace
