// decal.place / decal.edit / decal.remove / decal.query (ROADMAP R24.1).

#include <string>

#include <gtest/gtest.h>

#include "engine/scene/components.hpp"
#include "engine/scene/decal.hpp"
#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;
namespace s = engine::scene;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class DecalCommands : public quat::test::WorldCommands {
protected:
    void SetUp() override { register_commands(); }
};

} // namespace

TEST_F(DecalCommands, PlaceReportsTheDecalAndItsPlacement) {
    const Json d = ok("decal.place", {{"position", {1.0, 0.0, -2.0}},
                                      {"normal", {0.0, 1.0, 0.0}},
                                      {"size", {3.0, 1.5}},
                                      {"rotation_deg", 30.0},
                                      {"name", "crack"},
                                      {"color", "#808080"},
                                      {"channels", {"albedo", "roughness"}},
                                      {"sort_order", 2}});
    EXPECT_EQ(d["name"], "crack");
    EXPECT_NEAR(d["size"][0].get<double>(), 3.0, 1e-5);
    EXPECT_NEAR(d["rotation_deg"].get<double>(), 30.0, 1e-3);
    EXPECT_EQ(d["decal"]["channels"], Json({"albedo", "roughness"}));
    const auto e = static_cast<entt::entity>(d["entity"].get<std::uint32_t>());
    ASSERT_TRUE(scene.registry().all_of<s::Decal>(e));
    EXPECT_EQ(scene.registry().get<s::Decal>(e).sort_order, 2);
    // The scene.* methods see it as a component like any other.
    EXPECT_EQ(ok("scene.get", {{"entity", "crack"}})["components"]["decal"]["sort_order"], 2);
}

// R24.3: the emissive channel and its luminance go through decal.place /
// decal.edit, and a bad luminance names its field.
TEST_F(DecalCommands, EmissiveChannelAndLuminance) {
    const Json d = ok("decal.place", {{"position", {0.0, 0.0, 0.0}},
                                      {"name", "sign"},
                                      {"channels", {"emissive"}},
                                      {"emissive_nits", {800.0, 400.0, 0.0}}});
    EXPECT_EQ(d["decal"]["channels"], Json({"emissive"}));
    EXPECT_EQ(d["decal"]["emissive_nits"], Json({800.0, 400.0, 0.0}));
    const auto e = static_cast<entt::entity>(d["entity"].get<std::uint32_t>());
    EXPECT_EQ(scene.registry().get<s::Decal>(e).emissive_nits, glm::vec3(800.0F, 400.0F, 0.0F));
    EXPECT_NEAR(ok("decal.edit", {{"entity", "sign"}, {"emissive_nits", {1.0, 2.0, 3.0}}})["decal"]
                                ["emissive_nits"][2].get<double>(), 3.0, 1e-6);
    EXPECT_TRUE(contains(err("decal.edit", {{"entity", "sign"}, {"emissive_nits", {-1.0, 0.0, 0.0}}},
                             code::invalid_params),
                         "emissive_nits"));
}

TEST_F(DecalCommands, EditIsAllOrNothingAndNamesTheField) {
    (void)ok("decal.place", {{"position", {0.0, 0.0, 0.0}}, {"name", "mark"}});
    const Json moved = ok("decal.edit", {{"entity", "mark"}, {"position", {4.0, 0.0, 0.0}},
                                         {"opacity", 0.5}});
    EXPECT_NEAR(moved["position"][0].get<double>(), 4.0, 1e-5);
    EXPECT_NEAR(moved["decal"]["opacity"].get<double>(), 0.5, 1e-6);
    const std::string msg = err("decal.edit", {{"entity", "mark"}, {"position", {9.0, 0.0, 0.0}},
                                               {"metallic", 3.0}},
                                code::invalid_params);
    EXPECT_TRUE(contains(msg, "metallic")) << msg;
    EXPECT_NEAR(ok("decal.query", {{"entity", "mark"}})["decals"][0]["position"][0].get<double>(),
                4.0, 1e-5);
    EXPECT_TRUE(contains(err("decal.edit", {{"opacity", 0.5}}, code::invalid_params), "entity"));
    EXPECT_TRUE(contains(err("decal.place", {{"size", 1.0}}, code::invalid_params), "position"));
    EXPECT_TRUE(contains(err("decal.place", {{"position", {0, 0, 0}}, {"glow", 1}},
                             code::invalid_params),
                         "glow"));
}

TEST_F(DecalCommands, QueryFindsDecalsInDrawOrder) {
    (void)ok("decal.place", {{"position", {0.0, 0.0, 0.0}}, {"size", 2.0}, {"name", "top"},
                             {"sort_order", 1}});
    (void)ok("decal.place", {{"position", {0.5, 0.0, 0.0}}, {"size", 2.0}, {"name", "under"}});
    (void)ok("decal.place", {{"position", {50.0, 0.0, 0.0}}, {"name", "far"}});
    const Json at = ok("decal.query", {{"at", {0.4, 0.0, 0.0}}});
    ASSERT_EQ(at["decals"].size(), 2U);
    EXPECT_EQ(at["decals"][0]["name"], "under");
    EXPECT_EQ(at["decals"][1]["name"], "top");
    const Json near = ok("decal.query", {{"near", {49.0, 0.0, 0.0}}, {"radius", 1.0}});
    ASSERT_EQ(near["decals"].size(), 1U);
    EXPECT_EQ(near["decals"][0]["name"], "far");
    const Json all = ok("decal.query", {{"limit", 2}});
    EXPECT_EQ(all["decals"].size(), 2U);
    EXPECT_EQ(all["total"], 3);
}

TEST_F(DecalCommands, RemoveDropsABareDecalEntity) {
    (void)ok("decal.place", {{"position", {0.0, 0.0, 0.0}}, {"name", "bare"}});
    const Json r = ok("decal.remove", {{"entity", "bare"}});
    EXPECT_EQ(r["removed"], true);
    EXPECT_EQ(r["destroyed"], true);
    (void)ok("decal.place", {{"position", {0.0, 0.0, 0.0}}, {"name", "kept"}});
    const Json k = ok("decal.remove", {{"entity", "kept"}, {"keep_entity", true}});
    EXPECT_EQ(k["destroyed"], false);
    EXPECT_TRUE(contains(err("decal.remove", {{"entity", "kept"}}, code::invalid_params), "no decal"));
}
