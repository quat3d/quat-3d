// scene::parse_query / run_query (issue #326): the query language, its
// validation messages, spatial filters, ordering, paging and pool narrowing.

#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_query.hpp"

namespace {

using Json = nlohmann::json;
namespace s = engine::scene;

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class SceneQuery : public ::testing::Test {
protected:
    s::Scene scene;

    entt::entity spawn(const std::string& name, glm::vec3 position, const Json& components = Json::object()) {
        const entt::entity e = scene.create_entity(name);
        scene.registry().get<s::Transform>(e).local = glm::translate(glm::mat4(1.0F), position);
        for (const auto& [key, value] : components.items()) {
            EXPECT_TRUE(s::apply_component(scene.registry(), e, key, value, true)) << key;
        }
        return e;
    }

    s::QueryResult run(const Json& spec) {
        auto q = s::parse_query(spec, s::component_registry());
        EXPECT_TRUE(q.has_value()) << spec.dump() << ": " << (q ? "" : q.error().message);
        if (!q) return s::QueryResult{};
        auto r = s::run_query(scene.registry(), *q);
        EXPECT_TRUE(r.has_value()) << spec.dump() << ": " << (r ? "" : r.error().message);
        return r ? *r : s::QueryResult{};
    }

    std::string error(const Json& spec) {
        auto q = s::parse_query(spec, s::component_registry());
        EXPECT_FALSE(q.has_value()) << spec.dump() << " parsed";
        return q ? std::string() : q.error().message;
    }

    std::vector<std::string> names(const s::QueryResult& r) {
        std::vector<std::string> out;
        for (const s::QueryHit& h : r.hits) out.push_back(scene.registry().get<s::Name>(h.entity).value);
        return out;
    }

    // Three lit cubes along +x, a sphere and an unlit plane.
    void populate() {
        spawn("cube_a", {0, 0, 0}, {{"primitive", {{"shape", "cube"}, {"roughness", 0.2}}},
                                    {"point_light", {{"radius", 2}}}});
        spawn("cube_b", {5, 0, 0}, {{"primitive", {{"shape", "cube"}, {"roughness", 0.6}}},
                                    {"point_light", {{"radius", 8}}}});
        spawn("cube_c", {10, 0, 0}, {{"primitive", {{"shape", "cube"}, {"roughness", 0.9}}},
                                     {"point_light", {{"radius", 4}}}});
        spawn("ball", {0, 3, 0}, {{"primitive", {{"shape", "sphere"}}}});
        spawn("floor", {0, -1, 0}, {{"primitive", {{"shape", "plane"}}}});
    }
};

TEST_F(SceneQuery, ComponentSets) {
    populate();
    spawn("empty", {0, 0, 0});
    EXPECT_EQ(run({}).total, 6U);
    EXPECT_EQ(run({{"all", {"primitive", "point_light"}}}).total, 3U);
    EXPECT_EQ(run({{"all", {"primitive"}}, {"none", {"point_light"}}}).total, 2U);
    EXPECT_EQ(run({{"any", {"point_light", "camera"}}}).total, 3U);
    EXPECT_EQ(run({{"none", {"primitive"}}}).total, 1U);
    EXPECT_EQ(run({{"name", "ball"}}).total, 1U);
    EXPECT_EQ(run({{"name_contains", "cube_"}}).total, 3U);
}

TEST_F(SceneQuery, FieldPredicates) {
    populate();
    EXPECT_EQ(names(run({{"where", {{{"component", "primitive"}, {"field", "shape"}, {"op", "eq"},
                                     {"value", "sphere"}}}}})),
              std::vector<std::string>{"ball"});
    // Floats compare with float precision: 0.6 matches the stored 0.6f.
    EXPECT_EQ(run({{"where", {{{"component", "primitive"}, {"field", "roughness"}, {"op", "eq"},
                               {"value", 0.6}}}}}).total, 1U);
    EXPECT_EQ(names(run({{"where", {{{"component", "point_light"}, {"field", "radius"}, {"op", "ge"},
                                     {"value", 4}}}}})),
              (std::vector<std::string>{"cube_b", "cube_c"}));
    EXPECT_EQ(run({{"where", {{{"component", "primitive"}, {"field", "shape"}, {"op", "in"},
                               {"value", {"plane", "sphere"}}}}}}).total, 2U);
    EXPECT_EQ(run({{"where", {{{"component", "primitive"}, {"field", "shape"}, {"op", "contains"},
                               {"value", "ph"}}}}}).total, 1U);
    EXPECT_EQ(run({{"where", {{{"component", "point_light"}, {"field", "radius"}, {"op", "exists"}}}}}).total,
              3U);
    // Paths reach into arrays by index or by x / y / z / w.
    EXPECT_EQ(names(run({{"where", {{{"component", "transform"}, {"field", "position.y"}, {"op", "gt"},
                                     {"value", 1}}}}})),
              std::vector<std::string>{"ball"});
    EXPECT_EQ(run({{"where", {{{"component", "transform"}, {"field", "position.0"}, {"op", "eq"},
                               {"value", 10}}}}}).total, 1U);
}

TEST_F(SceneQuery, BooleanTree) {
    populate();
    const Json small = {{"component", "point_light"}, {"field", "radius"}, {"op", "lt"}, {"value", 3}};
    const Json big = {{"component", "point_light"}, {"field", "radius"}, {"op", "gt"}, {"value", 6}};
    EXPECT_EQ(names(run({{"where", {{{"or", {small, big}}}}}})),
              (std::vector<std::string>{"cube_a", "cube_b"}));
    EXPECT_EQ(names(run({{"where", {{{"not", {{"or", {small, big}}}}}}}, {"all", {"point_light"}}})),
              std::vector<std::string>{"cube_c"});
    // A leaf needs its component: `not` of it matches entities without one.
    EXPECT_EQ(run({{"where", {{{"not", small}}}}}).total, 4U);
    EXPECT_EQ(run({{"where", {{{"and", {small, big}}}}}}).total, 0U);
}

TEST_F(SceneQuery, SpatialFiltersAndDistanceOrder) {
    populate();
    const s::QueryResult near = run({{"near", {{"point", {4, 0, 0}}, {"radius", 4.5}}}, {"sort", "distance"}});
    EXPECT_EQ(names(near), (std::vector<std::string>{"cube_b", "cube_a", "floor"}));
    ASSERT_EQ(near.hits.size(), 3U);
    EXPECT_FLOAT_EQ(near.hits[0].distance, 1.0F);
    EXPECT_FLOAT_EQ(near.hits[1].world_position.x, 0.0F);

    EXPECT_EQ(names(run({{"box", {{"min", {-1, 2, -1}}, {"max", {1, 4, 1}}}}})),
              std::vector<std::string>{"ball"});

    // World positions are exact through the hierarchy, even before a tick.
    const entt::entity parent = spawn("group", {100, 0, 0});
    const entt::entity child = spawn("child", {1, 0, 0});
    ASSERT_TRUE(scene.set_parent(child, parent));
    const s::QueryResult far = run({{"near", {{"point", {101, 0, 0}}, {"radius", 0.1}}}});
    EXPECT_EQ(names(far), std::vector<std::string>{"child"});
}

TEST_F(SceneQuery, StableOrderAndPaging) {
    for (int i = 0; i < 25; ++i) spawn("n" + std::to_string(24 - i), {float(i), 0, 0});
    const s::QueryResult first = run({{"limit", 10}});
    EXPECT_EQ(first.total, 25U);
    ASSERT_EQ(first.hits.size(), 10U);
    for (std::size_t i = 1; i < first.hits.size(); ++i) {
        EXPECT_LT(entt::to_integral(first.hits[i - 1].entity), entt::to_integral(first.hits[i].entity));
    }
    const s::QueryResult last = run({{"limit", 10}, {"offset", 20}});
    EXPECT_EQ(last.hits.size(), 5U);
    EXPECT_TRUE(run({{"offset", 30}}).hits.empty());

    const s::QueryResult by_name = run({{"sort", "name"}, {"limit", 3}});
    EXPECT_EQ(names(by_name), (std::vector<std::string>{"n0", "n1", "n10"}));
}

TEST_F(SceneQuery, WalksTheSmallestPool) {
    for (int i = 0; i < 200; ++i) spawn("filler", {0, 0, 0});
    spawn("lamp", {0, 0, 0}, {{"point_light", {{"radius", 3}}}});
    const s::QueryResult lamps = run({{"all", {"point_light"}}});
    EXPECT_EQ(lamps.total, 1U);
    EXPECT_EQ(lamps.scanned, 1U);
    // A top-level field predicate narrows the same way.
    const s::QueryResult wide = run({{"where", {{{"component", "point_light"}, {"field", "radius"},
                                                 {"op", "gt"}, {"value", 1}}}}});
    EXPECT_EQ(wide.total, 1U);
    EXPECT_EQ(wide.scanned, 1U);
    // No pool yet for a component nobody carries: nothing is scanned.
    EXPECT_EQ(run({{"all", {"camera"}}}).scanned, 0U);
}

TEST_F(SceneQuery, WarnsAboutFieldsNoEntityHas) {
    populate();
    const s::QueryResult r = run({{"where", {{{"component", "point_light"}, {"field", "radiu"},
                                              {"op", "eq"}, {"value", 2}}}}});
    EXPECT_EQ(r.total, 0U);
    ASSERT_EQ(r.warnings.size(), 1U);
    EXPECT_TRUE(contains(r.warnings[0], "where[0]")) << r.warnings[0];
    EXPECT_TRUE(contains(r.warnings[0], "'radiu'")) << r.warnings[0];
}

TEST_F(SceneQuery, PreciseErrors) {
    EXPECT_TRUE(contains(error({{"all", {"pointlight"}}}), "all[0]: unknown component 'pointlight' (known: "));
    EXPECT_TRUE(contains(error({{"alll", {"primitive"}}}), "alll"));
    EXPECT_TRUE(contains(error({{"all", {"primitive"}}, {"none", {"primitive"}}}), "none: 'primitive'"));
    EXPECT_TRUE(contains(error({{"where", {{{"component", "primitive"}, {"op", "gte"}, {"value", 1}}}}}),
                         "where[0].op: unknown operator 'gte'"));
    EXPECT_TRUE(contains(error({{"where", {{{"component", "primitive"}, {"op", "eq"}}}}}),
                         "where[0].value: required"));
    EXPECT_TRUE(contains(error({{"where", {{{"component", "primitive"}, {"op", "exists"}, {"value", 1}}}}}),
                         "'exists' takes no value"));
    EXPECT_TRUE(contains(error({{"where", {{{"component", "primitive"}, {"op", "in"}, {"value", 1}}}}}),
                         "'in' takes a non-empty array"));
    EXPECT_TRUE(contains(error({{"where", {{{"component", "primitive"}, {"op", "lt"}, {"value", {1}}}}}}),
                         "'lt' compares numbers or strings"));
    EXPECT_TRUE(contains(error({{"where", {{{"component", "primitive"}, {"field", "a..b"}, {"op", "exists"}}}}}),
                         "where[0].field"));
    EXPECT_TRUE(contains(error({{"where", {{{"or", Json::array()}}}}}), "where[0].or: expected a non-empty"));
    EXPECT_TRUE(contains(error({{"where", {{{"or", {{{"component", "primitive"}, {"op", "eq"}, {"valu", 1}}}}}}}}),
                         "where[0].or[0]"));
    EXPECT_TRUE(contains(error({{"where", Json::object()}}), "where: expected an array"));
    EXPECT_TRUE(contains(error({{"sort", "distance"}}), "needs `near`"));
    EXPECT_TRUE(contains(error({{"near", {{"point", {0, 0}}, {"radius", 1}}}}), "near.point"));
    EXPECT_TRUE(contains(error({{"near", {{"point", {0, 0, 0}}}}}), "near.radius: required"));
    EXPECT_TRUE(contains(error({{"box", {{"min", {1, 0, 0}}, {"max", {0, 1, 1}}}}}), "min must be <= max"));
    EXPECT_TRUE(contains(error({{"limit", 5000}}), "limit"));

    // Bounded work: node count and nesting depth.
    Json deep = {{"component", "primitive"}, {"op", "exists"}};
    for (int i = 0; i < 10; ++i) deep = {{"not", deep}};
    EXPECT_TRUE(contains(error({{"where", {deep}}}), "nest too deeply"));
    Json many = Json::array();
    for (int i = 0; i < 70; ++i) many.push_back({{"component", "primitive"}, {"op", "exists"}});
    EXPECT_TRUE(contains(error({{"where", many}}), "too many predicates"));
}

TEST(SceneQueryPaths, ResolveFieldPath) {
    const Json v = {{"position", {1, 2, 3}}, {"tags", {{"a", true}}}, {"list", {{{"k", 7}}}}};
    const auto path = [](const std::string& field) { return *s::parse_field_path(field, "f", 8); };
    ASSERT_NE(s::resolve_field_path(v, path("position.z")), nullptr);
    EXPECT_EQ(*s::resolve_field_path(v, path("position.z")), 3);
    EXPECT_EQ(*s::resolve_field_path(v, path("list.0.k")), 7);
    EXPECT_EQ(*s::resolve_field_path(v, path("tags.a")), true);
    EXPECT_EQ(s::resolve_field_path(v, path("position.w")), nullptr);
    EXPECT_EQ(s::resolve_field_path(v, path("position.-1")), nullptr);
    EXPECT_EQ(s::resolve_field_path(v, path("missing")), nullptr);
    EXPECT_EQ(*s::resolve_field_path(v, path("")), v);
    EXPECT_FALSE(s::parse_field_path("a.", "f", 8).has_value());
    EXPECT_FALSE(s::parse_field_path("a.b.c", "f", 2).has_value());
}

} // namespace
