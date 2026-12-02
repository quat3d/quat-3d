// scene.query through RpcServer::call (issue #326): the reply shape, the
// requested fields, paging and invalid_params errors. The query language
// itself is covered by tests/scene/scene_query_test.cpp.

#include <algorithm>
#include <string>

#include <gtest/gtest.h>

#include "remote/world_fixture.hpp"

namespace {

using quat::test::Json;
namespace code = engine::remote::rpc_code;

class SceneQueryCommand : public quat::test::WorldCommands {
protected:
    void SetUp() override {
        register_commands();
        for (int i = 0; i < 5; ++i) {
            ok("scene.create",
               {{"name", "unit" + std::to_string(i)},
                {"components",
                 {{"transform", {{"position", {i * 2, 0, 0}}}},
                  {"primitive", {{"shape", i % 2 == 0 ? "cube" : "sphere"}}},
                  {"point_light", {{"radius", i + 1}}}}}});
        }
        ok("scene.create", {{"name", "ground"}, {"components", {{"primitive", {{"shape", "plane"}}}}}});
    }
};

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

TEST_F(SceneQueryCommand, ReturnsPageWithFieldsAndDistance) {
    const Json r = ok("scene.query",
                      {{"all", {"point_light"}},
                       {"where", {{{"component", "primitive"}, {"field", "shape"}, {"op", "eq"}, {"value", "cube"}}}},
                       {"near", {{"point", {0, 0, 0}}, {"radius", 100}}},
                       {"sort", "distance"},
                       {"limit", 2},
                       {"fields", {"point_light.radius", "transform.position.x", "primitive", "camera"}},
                       {"components", true}});
    EXPECT_EQ(r["total"], 3);
    EXPECT_EQ(r["next_offset"], 2);
    EXPECT_EQ(r["scanned"], 5);
    ASSERT_EQ(r["entities"].size(), 2U);
    const Json& first = r["entities"][0];
    EXPECT_EQ(first["name"], "unit0");
    EXPECT_FLOAT_EQ(first["distance"].get<float>(), 0.0F);
    EXPECT_FLOAT_EQ(first["values"]["point_light.radius"].get<float>(), 1.0F);
    EXPECT_FLOAT_EQ(first["values"]["transform.position.x"].get<float>(), 0.0F);
    EXPECT_EQ(first["values"]["primitive"]["shape"], "cube");
    EXPECT_TRUE(first["values"]["camera"].is_null());
    EXPECT_NE(std::find(first["components"].begin(), first["components"].end(), "point_light"),
              first["components"].end());
    EXPECT_EQ(r["entities"][1]["name"], "unit2");
    EXPECT_FLOAT_EQ(r["entities"][1]["world_position"][0].get<float>(), 4.0F);

    const Json rest = ok("scene.query", {{"all", {"point_light"}}, {"offset", 4}});
    EXPECT_EQ(rest["entities"].size(), 1U);
    EXPECT_TRUE(rest["next_offset"].is_null());
    EXPECT_FALSE(rest["entities"][0].contains("distance"));
    EXPECT_FALSE(rest["entities"][0].contains("values"));
}

TEST_F(SceneQueryCommand, EmptyParamsListEverything) {
    const Json r = ok("scene.query", Json::object());
    EXPECT_EQ(r["total"], 6);
    EXPECT_FALSE(r.contains("warnings"));
}

TEST_F(SceneQueryCommand, ReportsMisspeltFields) {
    const Json r = ok("scene.query", {{"where", {{{"component", "point_light"}, {"field", "raduis"},
                                                  {"op", "gt"}, {"value", 1}}}}});
    EXPECT_EQ(r["total"], 0);
    ASSERT_TRUE(r.contains("warnings"));
    EXPECT_TRUE(contains(r["warnings"][0].get<std::string>(), "raduis"));
}

TEST_F(SceneQueryCommand, InvalidParams) {
    EXPECT_TRUE(contains(err("scene.query", {{"all", {"lights"}}}, code::invalid_params),
                         "all[0]: unknown component 'lights'"));
    EXPECT_TRUE(contains(err("scene.query", {{"fields", {"healt.value"}}}, code::invalid_params),
                         "fields[0]: unknown component 'healt'"));
    EXPECT_TRUE(contains(err("scene.query", {{"fields", "primitive"}}, code::invalid_params), "fields:"));
    EXPECT_TRUE(contains(err("scene.query", {{"components", 1}}, code::invalid_params), "components:"));
    EXPECT_TRUE(contains(err("scene.query", {{"limt", 5}}, code::invalid_params), "limt"));
    EXPECT_TRUE(contains(err("scene.query", {{"where", {{{"component", "primitive"}, {"op", "between"},
                                                         {"value", 1}}}}},
                             code::invalid_params),
                         "where[0].op: unknown operator 'between'"));
}

} // namespace
