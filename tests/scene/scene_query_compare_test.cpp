// scene::run_query review fixes (issue #326): integers compare exactly, a
// field compared with an operand of another type is an error, and keyset
// cursors page without skipping or repeating when the scene changes.

#include <cstdint>
#include <expected>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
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

// A game-style component with one integer field (ids, counts).
struct Counter {
    std::uint64_t value = 0;
};

class SceneQueryCompare : public ::testing::Test {
protected:
    s::Scene scene;

    static void SetUpTestSuite() {
        s::ComponentCodec codec{.name = "test_counter", .summary = "An integer field"};
        codec.encode = [](const entt::registry& r, entt::entity e, const s::EncodeOptions&) {
            return Json{{"value", r.get<Counter>(e).value}};
        };
        codec.apply = [](entt::registry& r, entt::entity e, const Json& v,
                         bool strict) -> std::expected<void, engine::core::Error> {
            Counter c = r.all_of<Counter>(e) ? r.get<Counter>(e) : Counter{};
            engine::core::JsonFields f(v, "test_counter", strict);
            f.integer("value", c.value, 0, std::numeric_limits<std::int64_t>::max());
            if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
            r.emplace_or_replace<Counter>(e, c);
            return {};
        };
        ASSERT_TRUE(s::component_registry().add(s::typed_codec<Counter>(std::move(codec))));
    }
    static void TearDownTestSuite() { (void)s::component_registry().remove("test_counter"); }

    entt::entity spawn(const std::string& name, glm::vec3 position, const Json& components = Json::object()) {
        const entt::entity e = scene.create_entity(name);
        scene.registry().get<s::Transform>(e).local = glm::translate(glm::mat4(1.0F), position);
        for (const auto& [key, value] : components.items()) {
            EXPECT_TRUE(s::apply_component(scene.registry(), e, key, value, true)) << key;
        }
        return e;
    }

    std::expected<s::QueryResult, engine::core::Error> run(const Json& spec) {
        auto q = s::parse_query(spec, s::component_registry());
        EXPECT_TRUE(q.has_value()) << spec.dump() << ": " << (q ? "" : q.error().message);
        if (!q) return std::unexpected(q.error());
        return s::run_query(scene.registry(), *q);
    }

    std::vector<std::string> names(const s::QueryResult& r) {
        std::vector<std::string> out;
        for (const s::QueryHit& h : r.hits) out.push_back(scene.registry().get<s::Name>(h.entity).value);
        return out;
    }

    static Json counter(const char* op, const Json& value) {
        return {{"where", {{{"component", "test_counter"}, {"field", "value"}, {"op", op}, {"value", value}}}}};
    }
};

TEST_F(SceneQueryCompare, IntegersCompareExactly) {
    for (const std::uint64_t v : {1048575ULL, 1048576ULL, 1048577ULL, 2147483647ULL, 2147483648ULL}) {
        spawn("c" + std::to_string(v), {0, 0, 0}, {{"test_counter", {{"value", v}}}});
    }
    EXPECT_EQ(names(*run(counter("eq", 1048577))), std::vector<std::string>{"c1048577"});
    EXPECT_EQ(names(*run(counter("eq", 2147483648ULL))), std::vector<std::string>{"c2147483648"});
    EXPECT_EQ(run(counter("in", {1048576, 2147483647}))->total, 2U);
    EXPECT_EQ(run(counter("lt", 1048577))->total, 2U);
    EXPECT_EQ(run(counter("gt", 2147483647))->total, 1U);
    EXPECT_EQ(run(counter("ne", 1048576))->total, 4U);
    EXPECT_EQ(run(counter("ge", -1))->total, 5U) << "a negative signed operand is below every unsigned value";
    // An integer field is exact against a float operand too.
    EXPECT_EQ(run(counter("eq", 1048577.0))->total, 1U);
    EXPECT_EQ(run(counter("eq", 1048577.5))->total, 0U);
    EXPECT_EQ(run(counter("lt", 1048576.5))->total, 2U);
}

TEST_F(SceneQueryCompare, ATypeMismatchIsAnError) {
    spawn("crate", {0, 0, 0}, {{"primitive", {{"shape", "cube"}}}});
    const auto shape = [](const char* op, const Json& value) {
        return Json{{"where", {{{"component", "primitive"}, {"field", "shape"}, {"op", op}, {"value", value}}}}};
    };
    auto r = run(shape("eq", 3));
    ASSERT_FALSE(r.has_value());
    EXPECT_TRUE(contains(r.error().message, "where[0]: primitive.shape on 'crate' (id ")) << r.error().message;
    EXPECT_TRUE(contains(r.error().message, "the field is a string but the value is a number")) << r.error().message;
    EXPECT_FALSE(run(shape("ne", 3)).has_value()) << "ne must not match everything on a mismatch";
    EXPECT_FALSE(run(shape("lt", 3)).has_value());
    r = run(shape("in", {1, 2}));
    ASSERT_FALSE(r.has_value());
    EXPECT_TRUE(contains(r.error().message, "no value in the list is")) << r.error().message;
    r = run({{"where", {{{"component", "primitive"}, {"field", "roughness"}, {"op", "contains"}, {"value", "x"}}}}});
    ASSERT_FALSE(r.has_value());
    EXPECT_TRUE(contains(r.error().message, "contains needs a string, array or object field")) << r.error().message;
    // Same types, or null: no error.
    EXPECT_TRUE(run(shape("eq", "cube")).has_value());
    EXPECT_TRUE(run(shape("in", {"cube", 1})).has_value());
    EXPECT_TRUE(run(shape("ne", nullptr)).has_value());
}

// Pages by `next` while entities come and go between pages: every entity
// alive throughout is seen exactly once.
TEST_F(SceneQueryCompare, CursorsNeverSkipOrRepeat) {
    std::vector<entt::entity> all;
    for (int i = 0; i < 30; ++i) all.push_back(spawn("e" + std::to_string(100 + i), {float(i), 0, 0}));
    for (const char* sort : {"id", "name", "distance"}) {
        std::multiset<std::string> seen;
        Json spec = {{"limit", 7}, {"sort", sort}, {"near", {{"point", {-1, 0, 0}}, {"radius", 1000}}}};
        int pages = 0;
        std::vector<entt::entity> made;
        while (true) {
            auto page = run(spec);
            ASSERT_TRUE(page.has_value());
            for (const std::string& n : names(*page)) seen.insert(n);
            if (!page->next) break;
            spec["cursor"] = s::encode_query_cursor(*page->next);
            // Churn: remove an entity already seen and add one.
            if (pages++ == 0) {
                scene.registry().destroy(page->hits.front().entity);
                made.push_back(spawn("late" + std::to_string(pages), {0.5F, 0, 0}));
            }
            ASSERT_LT(pages, 20);
        }
        for (int i = 1; i < 30; ++i) {
            const std::string n = "e" + std::to_string(100 + i);
            if (scene.registry().valid(all[static_cast<std::size_t>(i)])) {
                EXPECT_EQ(seen.count(n), 1U) << sort << ": " << n;
            }
        }
        for (const entt::entity e : made) scene.registry().destroy(e);
    }
}

TEST_F(SceneQueryCompare, CursorErrors) {
    spawn("a", {0, 0, 0});
    const auto err = [&](const Json& spec) {
        auto q = s::parse_query(spec, s::component_registry());
        EXPECT_FALSE(q.has_value()) << spec.dump();
        return q ? std::string() : q.error().message;
    };
    EXPECT_TRUE(contains(err({{"cursor", "i:3"}, {"offset", 2}}), "not both"));
    EXPECT_TRUE(contains(err({{"cursor", "n:3:a"}}), "same sort"));
    EXPECT_TRUE(contains(err({{"cursor", "garbage"}}), "cursor:"));
    EXPECT_TRUE(contains(err({{"cursor", "d:3:zz"}, {"sort", "distance"}, {"near", {{"point", {0, 0, 0}}, {"radius", 1}}}}),
                         "cursor:"));
    const s::QueryCursor c{.sort = s::QuerySort::distance, .id = 5, .name = {}, .distance = 1.25F};
    auto q = s::parse_query({{"cursor", s::encode_query_cursor(c)}, {"sort", "distance"},
                             {"near", {{"point", {0, 0, 0}}, {"radius", 1}}}},
                            s::component_registry());
    ASSERT_TRUE(q.has_value()) << q.error().message;
    EXPECT_EQ(q->after->distance, 1.25F);
    EXPECT_EQ(q->after->id, 5U);
}

} // namespace
