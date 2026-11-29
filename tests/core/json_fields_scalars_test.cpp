// JsonFields' loose scalar readers: untrusted values convert only when they
// have the expected JSON type (CLAUDE.md: never call get<> on request data).

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"

namespace {

using engine::core::JsonFields;
using Json = nlohmann::json;

TEST(JsonFieldsScalars, ReadBoolAcceptsOnlyBooleans) {
    bool b = false;
    EXPECT_TRUE(JsonFields::read_bool(Json(true), b));
    EXPECT_TRUE(b);
    EXPECT_TRUE(JsonFields::read_bool(Json(false), b));
    EXPECT_FALSE(b);
    b = true;
    for (const Json& v : {Json(1), Json(0), Json("true"), Json(nullptr), Json::array({true}),
                          Json::object()}) {
        EXPECT_FALSE(JsonFields::read_bool(v, b)) << v.dump();
        EXPECT_TRUE(b) << "a rejected value leaves the output alone: " << v.dump();
    }
}

TEST(JsonFieldsScalars, ReadFloatAndIntRejectOtherTypes) {
    float         f = 0.0F;
    std::int64_t  i = 0;
    EXPECT_FALSE(JsonFields::read_float(Json(true), f));
    EXPECT_FALSE(JsonFields::read_int(Json(true), i));
    EXPECT_TRUE(JsonFields::read_float(Json(2.5), f));
    EXPECT_FLOAT_EQ(f, 2.5F);
    EXPECT_TRUE(JsonFields::read_int(Json(7), i));
    EXPECT_EQ(i, 7);
    EXPECT_FALSE(JsonFields::read_int(Json(7.5), i));
}

TEST(JsonFieldsScalars, ReadVec2TakesExactlyTwoFiniteNumbers) {
    glm::vec2 v{9.0F};
    EXPECT_TRUE(JsonFields::read_vec2(Json::array({1.5, -2}), v));
    EXPECT_EQ(v, glm::vec2(1.5F, -2.0F));
    for (const Json& bad : {Json::array({1}), Json::array({1, 2, 3}), Json::array({1, "x"}),
                            Json("1,2"), Json::object(), Json::array({1e300, 0})}) {
        glm::vec2 out{7.0F};
        EXPECT_FALSE(JsonFields::read_vec2(bad, out)) << bad.dump();
        EXPECT_EQ(out, glm::vec2(7.0F)) << "untouched on failure";
    }
}

// numbers(): a bounded array of bounded numbers; nothing changes on error.
TEST(JsonFieldsScalars, NumbersReadsABoundedArray) {
    std::vector<float> out = {9.0F};
    {
        const Json  v = {{"curve", {0.5, 1, -2}}};
        JsonFields f(v, "climate");
        f.numbers("curve", out, 1, 4, -5.0, 5.0);
        ASSERT_TRUE(f.finish()) << f.finish().error().message;
        EXPECT_EQ(out, (std::vector<float>{0.5F, 1.0F, -2.0F}));
    }
    for (const Json& bad : {Json::array(), Json::array({1, 2, 3, 4, 5}), Json::array({1, "2"}),
                            Json::array({1, 6}), Json::array({true}), Json(3), Json::object()}) {
        std::vector<float> kept = {7.0F};
        const Json         v = {{"curve", bad}};
        JsonFields         f(v, "climate");
        f.numbers("curve", kept, 1, 4, -5.0, 5.0);
        const auto r = f.finish();
        ASSERT_FALSE(r) << bad.dump();
        EXPECT_NE(r.error().message.find("climate.curve: expected an array of 1..4 numbers in [-5, 5]"),
                  std::string::npos)
            << r.error().message;
        EXPECT_EQ(kept, std::vector<float>{7.0F}) << bad.dump();
    }
    // A caller's own message.
    const Json v = {{"curve", "x"}};
    JsonFields f(v, "");
    f.numbers("curve", out, 1, 4, 0.0, 1.0, "expected keys");
    EXPECT_EQ(f.finish().error().message, "curve: expected keys");
}

} // namespace
