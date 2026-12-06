// Decal component codec and control surface (R24.1): scene files, the
// scene.* / decal.* remote methods, Lua and the editor read and write decals
// through them.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/decal.hpp"
#include "engine/scene/decal_api.hpp"
#include "engine/scene/scene.hpp"
#include "support/expect_ok.hpp"

namespace {

using json = nlohmann::json;
namespace s = engine::scene;

class DecalCodec : public ::testing::Test {
protected:
    entt::registry r;
    entt::entity   e = r.create();

    [[nodiscard]] auto apply(const json& v, bool strict = true) {
        return s::apply_component(r, e, "decal", v, strict);
    }
    [[nodiscard]] const s::Decal& decal() const { return r.get<s::Decal>(e); }
};

void expect_vec3_near(const glm::vec3& a, const glm::vec3& b, float tol = 1e-4F) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

} // namespace

TEST_F(DecalCodec, RoundTripsEveryField) {
    const json authored = {{"albedo", "assets/decals/arrow.png"},
                           {"normal_map", "assets/decals/arrow_n.png"},
                           {"orm", "assets/decals/arrow_orm.ktx2"},
                           {"color", {0.5, 0.25, 1.0}},
                           {"opacity", 0.75},
                           {"roughness", 0.3},
                           {"metallic", 0.6},
                           {"normal_strength", 2.0},
                           {"channels", {"albedo", "metallic"}},
                           {"angle_fade", {30.0, 70.0}},
                           {"edge_fade", 0.2},
                           {"sort_order", -3},
                           {"fade_distance", 40.0},
                           {"fade_length", 8.0}};
    ASSERT_OK(apply(authored));
    EXPECT_EQ(decal().albedo, "assets/decals/arrow.png");
    EXPECT_EQ(decal().orm, "assets/decals/arrow_orm.ktx2");
    EXPECT_FLOAT_EQ(decal().color.g, 0.25F);
    EXPECT_FLOAT_EQ(decal().color.a, 0.75F);
    EXPECT_EQ(decal().channels, s::decal_albedo | s::decal_metallic);
    EXPECT_FLOAT_EQ(decal().angle_fade_end, 70.0F);
    EXPECT_EQ(decal().sort_order, -3);
    const json encoded = s::encode_components(r, e)["decal"];
    EXPECT_EQ(encoded["channels"], json({"albedo", "metallic"}));
    entt::registry r2;
    const entt::entity e2 = r2.create();
    ASSERT_OK(s::apply_component(r2, e2, "decal", encoded, true));
    EXPECT_EQ(s::encode_components(r2, e2)["decal"], encoded);
}

// R24.3: the emissive channel and its luminance round-trip, and a bad
// luminance names its field.
TEST_F(DecalCodec, EmissiveChannelAndLuminanceRoundTrip) {
    ASSERT_OK(apply({{"channels", {"albedo", "emissive"}}, {"emissive_nits", {400.0, 200.0, 0.0}}}));
    EXPECT_EQ(decal().channels, s::decal_albedo | s::decal_emissive);
    EXPECT_EQ(decal().emissive_nits, glm::vec3(400.0F, 200.0F, 0.0F));
    const json encoded = s::encode_components(r, e)["decal"];
    EXPECT_EQ(encoded["channels"], json({"albedo", "emissive"}));
    EXPECT_EQ(encoded["emissive_nits"], json({400.0, 200.0, 0.0}));
    ASSERT_OK(apply({{"emissive_nits", {100000.0, 0.0, 0.0}}})); // sun-scale emitters
    auto bad = apply({{"emissive_nits", {-1.0, 0.0, 0.0}}});
    ASSERT_FALSE(bad.has_value());
    EXPECT_NE(bad.error().message.find("emissive_nits"), std::string::npos) << bad.error().message;
    EXPECT_EQ(s::Decal{}.emissive_nits, glm::vec3(0.0F)) << "default: no glow";
}

TEST_F(DecalCodec, DefaultsAreUsable) {
    ASSERT_OK(apply(json::object()));
    EXPECT_EQ(decal().channels, s::decal_default_channels);
    EXPECT_EQ(decal().color, glm::vec4(1.0F));
    EXPECT_LT(decal().angle_fade_start, decal().angle_fade_end);
}

TEST_F(DecalCodec, RejectsBadFieldsWithPreciseErrors) {
    ASSERT_OK(apply({{"roughness", 0.5}}));
    const auto expect_error = [&](const json& v, const std::string& part) {
        auto r = apply(v);
        ASSERT_FALSE(r.has_value()) << v.dump();
        EXPECT_NE(r.error().message.find(part), std::string::npos) << r.error().message;
    };
    expect_error({{"albedo", "../outside.png"}}, "albedo");
    expect_error({{"albedo", "/etc/passwd"}}, "albedo");
    expect_error({{"channels", {"albedo", "albedo"}}}, "channels");
    expect_error({{"channels", {"glow"}}}, "channels");
    expect_error({{"angle_fade", {80.0, 30.0}}}, "angle_fade");
    expect_error({{"angle_fade", {10.0, 120.0}}}, "angle_fade");
    expect_error({{"opacity", 2.0}}, "opacity");
    expect_error({{"normal_strength", -1.0}}, "normal_strength");
    expect_error({{"sort_order", 1.5}}, "sort_order");
    expect_error({{"colour", "#ff0000"}}, "colour");
    EXPECT_FLOAT_EQ(decal().roughness, 0.5F); // nothing changed
}

TEST(DecalPlacement, FloorsWallsAndTurnsRoundTrip) {
    // On the floor, unturned: the box is axis-aligned, sized x / z, depth y.
    s::DecalPlacement floor;
    floor.position = {1.0F, 0.0F, 2.0F};
    floor.size = {4.0F, 2.0F};
    floor.depth = 0.5F;
    const glm::mat4 m = s::decal_placement_matrix(floor);
    expect_vec3_near(glm::vec3(m[0]), {4, 0, 0});
    expect_vec3_near(glm::vec3(m[1]), {0, 0.5F, 0});
    expect_vec3_near(glm::vec3(m[2]), {0, 0, 2});
    expect_vec3_near(glm::vec3(m[3]), {1, 0, 2});
    // On a wall facing +Z: the texture's top edge (-z) faces up.
    s::DecalPlacement wall;
    wall.normal = {0.0F, 0.0F, 1.0F};
    const glm::mat4 w = s::decal_placement_matrix(wall);
    expect_vec3_near(-glm::normalize(glm::vec3(w[2])), {0, 1, 0});
    expect_vec3_near(glm::normalize(glm::vec3(w[1])), {0, 0, 1});
    EXPECT_GT(glm::determinant(glm::mat3(w)), 0.0F); // a rotation, never a mirror
    // Any placement survives the round trip.
    for (const glm::vec3 n : {glm::vec3(0, 1, 0), glm::vec3(0.3F, 0.9F, -0.2F), glm::vec3(1, 0, 0),
                              glm::vec3(0, -1, 0), glm::vec3(-0.5F, 0.2F, 0.8F)}) {
        for (const float turn : {0.0F, 30.0F, -100.0F}) {
            s::DecalPlacement p;
            p.position = {3.0F, -1.0F, 7.0F};
            p.normal = glm::normalize(n);
            p.size = {2.5F, 1.5F};
            p.depth = 0.8F;
            p.rotation_deg = turn;
            const s::DecalPlacement back = s::decal_placement_of(s::decal_placement_matrix(p));
            expect_vec3_near(back.position, p.position);
            expect_vec3_near(back.normal, p.normal);
            EXPECT_NEAR(back.size.x, 2.5F, 1e-4F);
            EXPECT_NEAR(back.size.y, 1.5F, 1e-4F);
            EXPECT_NEAR(back.depth, 0.8F, 1e-4F);
            EXPECT_NEAR(back.rotation_deg, turn, 1e-2F) << "normal " << n.x << "," << n.y << "," << n.z;
        }
    }
}

TEST(DecalApi, PlacesEditsAndQueries) {
    s::Scene scene;
    auto a = s::place_decal(scene, {{"position", {0, 0, 0}},
                                    {"size", {2, 2}},
                                    {"name", "puddle"},
                                    {"sort_order", 5},
                                    {"color", "#ff0000"}});
    ASSERT_OK(a);
    auto b = s::place_decal(scene, {{"position", {0.5, 0, 0}}, {"normal", {0, 1, 0}}, {"size", 1}});
    ASSERT_OK(b);
    auto& r = scene.registry();
    EXPECT_EQ(r.get<s::Name>(*a).value, "puddle");
    EXPECT_EQ(r.get<s::Name>(*b).value, "decal");
    EXPECT_EQ(r.get<s::Decal>(*a).sort_order, 5);

    // Both contain the point; b (order 0) draws first.
    auto at = s::query_decals(r, {{"at", {0.4, 0.0, 0.0}}});
    ASSERT_OK(at);
    EXPECT_EQ(*at, (std::vector<entt::entity>{*b, *a}));
    // a spans x -1..1 (1.5 m from the point), b spans 0..1 (2.5 m).
    auto near = s::query_decals(r, {{"near", {-2.5, 0.0, 0.0}}, {"radius", 1.6}});
    ASSERT_OK(near);
    EXPECT_EQ(*near, (std::vector<entt::entity>{*a}));
    std::size_t total = 0;
    auto all = s::query_decals(r, {{"limit", 1}}, &total);
    ASSERT_OK(all);
    EXPECT_EQ(all->size(), 1U);
    EXPECT_EQ(total, 2U);

    // Edit: move a, keep its size; change a field.
    ASSERT_OK(s::edit_decal(scene, *a, {{"position", {10, 1, 0}}, {"opacity", 0.5}}));
    const json report = s::decal_report(r, *a);
    EXPECT_EQ(report["name"], "puddle");
    EXPECT_NEAR(report["position"][0].get<double>(), 10.0, 1e-5);
    EXPECT_NEAR(report["size"][0].get<double>(), 2.0, 1e-5);
    EXPECT_NEAR(report["decal"]["opacity"].get<double>(), 0.5, 1e-6);
    EXPECT_EQ(report["decal"]["sort_order"], 5);

    // All or nothing: a bad decal field leaves the placement unchanged.
    EXPECT_FALSE(s::edit_decal(scene, *a, {{"position", {0, 0, 0}}, {"roughness", 7}}).has_value());
    EXPECT_NEAR(s::decal_report(r, *a)["position"][0].get<double>(), 10.0, 1e-5);
    // Errors name the field.
    auto missing = s::place_decal(scene, {{"size", 1}});
    ASSERT_FALSE(missing.has_value());
    EXPECT_NE(missing.error().message.find("position"), std::string::npos);
    auto zero = s::place_decal(scene, {{"position", {0, 0, 0}}, {"normal", {0, 0, 0}}});
    ASSERT_FALSE(zero.has_value());
    EXPECT_NE(zero.error().message.find("normal"), std::string::npos);
    // Null params mean "every decal" (the JsonFields reader must not read a
    // temporary: this case once read a destroyed copy).
    auto every = s::query_decals(r, json(nullptr), &total);
    ASSERT_OK(every);
    EXPECT_EQ(every->size(), 2U);
    auto both = s::query_decals(r, {{"at", {0, 0, 0}}, {"near", {0, 0, 0}}});
    EXPECT_FALSE(both.has_value());
    // A plain entity is no decal.
    const entt::entity plain = scene.create_entity("plain");
    EXPECT_FALSE(s::edit_decal(scene, plain, {{"opacity", 0.5}}).has_value());
}

TEST(DecalApi, ChecksTexturesAgainstTheProjectWhenGivenARoot) {
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "quat_decal_api_test";
    std::error_code ec;
    std::filesystem::create_directories(root / "assets", ec);
    {
        std::ofstream(root / "assets" / "mark.png", std::ios::binary) << "x";
        std::ofstream(root / "assets" / "notes.txt") << "x";
    }
    s::Scene scene;
    EXPECT_TRUE(s::place_decal(scene, {{"position", {0, 0, 0}}, {"albedo", "assets/mark.png"}}, root)
                    .has_value());
    auto missing =
        s::place_decal(scene, {{"position", {0, 0, 0}}, {"albedo", "assets/none.png"}}, root);
    ASSERT_FALSE(missing.has_value());
    EXPECT_NE(missing.error().message.find("albedo"), std::string::npos);
    auto text = s::place_decal(scene, {{"position", {0, 0, 0}}, {"normal_map", "assets/notes.txt"}}, root);
    ASSERT_FALSE(text.has_value());
    EXPECT_NE(text.error().message.find("normal_map"), std::string::npos);
    std::filesystem::remove_all(root, ec);
}

// The renderer also loads built-in decal textures from the engine's data
// root, so the API accepts them (one resolver, core::find_file_in_roots).
TEST(DecalApi, AcceptsBuiltInTexturesTheRendererWouldLoad) {
    const std::filesystem::path base = std::filesystem::temp_directory_path() / "quat_decal_api_roots";
    const std::filesystem::path project = base / "project";
    const std::filesystem::path engine = base / "engine";
    std::error_code ec;
    std::filesystem::create_directories(project / "assets", ec);
    std::filesystem::create_directories(engine / "assets" / "decals", ec);
    { std::ofstream(engine / "assets" / "decals" / "crack.png", std::ios::binary) << "x"; }
    s::Scene scene;
    const nlohmann::json spec{{"position", {0, 0, 0}}, {"albedo", "assets/decals/crack.png"}};
    EXPECT_FALSE(s::place_decal(scene, spec, project).has_value()) << "no engine root: not found";
    EXPECT_TRUE(s::place_decal(scene, spec, s::DecalTextureRoots{project, engine}).has_value());
    EXPECT_FALSE(s::place_decal(scene, {{"position", {0, 0, 0}}, {"albedo", "assets/decals/none.png"}},
                                s::DecalTextureRoots{project, engine})
                     .has_value());
    EXPECT_FALSE(s::place_decal(scene, {{"position", {0, 0, 0}}, {"albedo", "../engine/assets/decals/crack.png"}},
                                s::DecalTextureRoots{project, engine})
                     .has_value())
        << "a path leaving the project is refused whatever the fallback holds";
    std::filesystem::remove_all(base, ec);
}
