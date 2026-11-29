#include <chrono>
#include <cmath>
#include <string>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/geometry_spec.hpp"
#include "support/expect_ok.hpp"

using nlohmann::json;
using engine::scene::generate_from_spec;

TEST(GeometrySpec, EveryGeneratorRuns) {
    const json roof = {{"type", "roof"},
                       {"polygon", {{0, 0}, {8, 0}, {8, 5}, {0, 5}}},
                       {"weights", {1, 0, 1, 0}},
                       {"base_height", 3.0},
                       {"height_scale", 0.8}};
    auto r = generate_from_spec(roof);
    ASSERT_OK(r);
    EXPECT_EQ(r->submeshes.size(), 2U); // slopes + gables
    const json sweep = {{"type", "sweep"},
                        {"path", {{0, 0, 0}, {4, 0, 0}, {6, 0, 3}}},
                        {"profile", {{-0.3, 0}, {0.3, 0}, {0.3, 1}, {-0.3, 1}}},
                        {"closed_profile", true}};
    EXPECT_OK(generate_from_spec(sweep));
    const json extrude = {{"type", "extrude"}, {"polygon", {{0, 0}, {4, 0}, {4, 3}, {0, 3}}}, {"height", 2.5},
                          {"taper", 0.2}};
    EXPECT_OK(generate_from_spec(extrude));
    const json stone = {{"type", "stone"}, {"seed", 42}, {"size", {0.5, 0.3, 0.4}}, {"chips", 4}};
    auto s = generate_from_spec(stone);
    ASSERT_OK(s);
    // Same spec, same mesh.
    auto again = generate_from_spec(stone);
    ASSERT_OK(again);
    EXPECT_EQ(engine::geometry::mesh_hash(*s), engine::geometry::mesh_hash(*again));
}

TEST(GeometrySpec, ErrorsNameTheField) {
    auto expect_error = [](const json& spec, const std::string& needle) {
        auto r = generate_from_spec(spec, "gen");
        ASSERT_FALSE(r.has_value()) << spec.dump();
        EXPECT_NE(r.error().message.find(needle), std::string::npos) << r.error().message;
    };
    expect_error(json::array(), "expected an object");
    expect_error({{"type", "castle"}}, "type");
    expect_error({{"type", "roof"}, {"polygon", {{0, 0}, {1, 0}}}}, "ring 0 has 2 points");
    expect_error({{"type", "roof"}, {"polygon", {{0, 0}, {0, 1}, {1, 1}, {1, 0}}}}, "counter-clockwise");
    expect_error({{"type", "roof"}, {"polygon", "square"}}, "polygon");
    expect_error({{"type", "roof"}, {"polygon", {{0, 0}, {1, 0}, {0, 1}}}, {"pitch", 30}}, "pitch");
    expect_error({{"type", "stone"}, {"subdivisions", 9}}, "subdivisions");
    expect_error({{"type", "sweep"}, {"path", {{0, 0, 0}}}, {"profile", {{0, 0}, {1, 0}}}}, "path");
    expect_error({{"type", "extrude"}, {"polygon", {{0, 0}, {1, 0}, {0, 1}}}, {"height", -1}}, "height");
    expect_error({{"type", "roof"}, {"polygon", {{0, 0}, {1, 0}, {0, 1}}}, {"base_height", "high"}}, "base_height");
    // Bounded: too many path x profile vertices is refused before generating.
    json path = json::array();
    for (int i = 0; i < 4000; ++i) path.push_back({i * 1.0, 0.0, 0.0});
    json profile = json::array();
    for (int i = 0; i < 300; ++i) profile.push_back({std::cos(i * 0.02), std::sin(i * 0.02)});
    expect_error({{"type", "sweep"}, {"path", path}, {"profile", profile}}, "vertex limit");
    // A footprint's rings together stay under the skeleton's vertex limit.
    json holes = json::array();
    for (int h = 0; h < 40; ++h) {
        json ring = json::array();
        for (int i = 0; i < 110; ++i) ring.push_back({h + 0.5 + 0.2 * std::cos(-i * 0.05), 0.5 + 0.2 * std::sin(-i * 0.05)});
        holes.push_back(ring);
    }
    expect_error({{"type", "roof"}, {"polygon", {{0, 0}, {50, 0}, {50, 1}, {0, 1}}}, {"holes", holes}},
                 "together");
}

// The review's pathological specs (seconds to minutes in the skeleton when
// only rings were bounded) are refused while reading, before any work.
TEST(GeometrySpec, PathologicalSpecsAreRefusedFast) {
    json outer = json::array();
    for (int i = 0; i < 2048; ++i) {
        const double a = 6.283185307179586 * i / 2048.0;
        outer.push_back({100.0 * std::cos(a), 100.0 * std::sin(a)});
    }
    auto ring = [](double cx, double cy, int n) {
        json r = json::array();
        for (int i = 0; i < n; ++i) {
            const double a = -6.283185307179586 * i / n;
            r.push_back({cx + 0.3 * std::cos(a), cy + 0.3 * std::sin(a)});
        }
        return r;
    };
    json many_holes = json::array();
    for (int h = 0; h < 256; ++h) many_holes.push_back(ring(-60.0 + (h % 16) * 8.0, -60.0 + (h / 16) * 8.0, 256));
    json few_big = json::array();
    for (int h = 0; h < 16; ++h) few_big.push_back(ring(-60.0 + h * 8.0, 0.0, 256));
    for (const json& holes : {many_holes, few_big}) {
        const auto start = std::chrono::steady_clock::now();
        auto r = generate_from_spec({{"type", "roof"}, {"polygon", outer}, {"holes", holes}});
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        EXPECT_FALSE(r.has_value());
        // Generous for unoptimised CI builds: parsing only, no skeleton.
        EXPECT_LT(ms, 250.0) << (r ? "" : r.error().message);
    }
}
