// The `scatter-curves` CI screenshot scene (assets/scenes/scatter_curves.json,
// ROADMAP R9.5), checked without a GPU: the scene's components go through the
// codec and scatter_system, and the placements must show what the render is
// meant to show — a hedge row with a gap at the tagged gate, flower bands
// with a cut-out around the well, a brushed wildflower patch kept off the
// path, and moss only on the wall's top.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scatter.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/spline.hpp"
#include "engine/spline/frames.hpp"
#include "engine/spline/queries.hpp"
#include "support/expect_ok.hpp"

namespace quat::test {
namespace {

namespace s = engine::scene;
using nlohmann::json;

struct Loaded {
    s::Scene scene;
    std::map<std::string, entt::entity> by_name;
};

void load(Loaded& out) {
    const std::filesystem::path file =
        std::filesystem::path(QUAT_PROJECT_ROOT) / "assets/scenes/scatter_curves.json";
    std::ifstream in(file);
    ASSERT_TRUE(in.good()) << file;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const json doc = json::parse(text, nullptr, false);
    ASSERT_FALSE(doc.is_discarded());
    entt::registry& r = out.scene.registry();
    for (const json& je : doc["entities"]) {
        const std::string name = je["name"].get<std::string>();
        const entt::entity e = out.scene.create_entity(name);
        for (const auto& [key, value] : je.items()) {
            if (key == "name" || key == "parent") continue;
            ASSERT_OK(s::apply_component(r, e, key, value, true)) << name << "." << key;
        }
        out.by_name[name] = e;
    }
    s::transform_system(r);
    (void)s::scatter_system(r, {});
}

[[nodiscard]] std::vector<glm::vec3> world_positions(const entt::registry& r, entt::entity e) {
    std::vector<glm::vec3> out;
    const glm::mat4& w = r.get<s::Transform>(e).world;
    for (const s::InstanceTransform& t : r.get<s::InstancedMesh>(e).instances) {
        out.emplace_back(w * glm::vec4(t.position, 1.0F));
    }
    return out;
}

TEST(ScatterCurvesScene, PlacementsShowEveryFeature) {
    Loaded l;
    load(l);
    if (::testing::Test::HasFatalFailure()) return;
    const entt::registry& r = l.scene.registry();
    for (const char* name : {"garden_path", "hedge_row", "topiary", "flower_band", "wildflowers", "wall_moss"}) {
        const auto* status = r.try_get<s::ScatterStatus>(l.by_name.at(name));
        ASSERT_NE(status, nullptr) << name;
        EXPECT_TRUE(status->warning.empty()) << name << ": " << status->warning;
        EXPECT_GT(r.get<s::InstancedMesh>(l.by_name.at(name)).instances.size(), 5U) << name;
    }

    // The gate: the path segment starting at point 2 (tag 1) leaves a gap in
    // the hedge row (2 m to its left); without the tag skip a hedge sits
    // within 0.25 m of the gate's middle.
    const s::Spline& path = r.get<s::Spline>(l.by_name.at("garden_path"));
    EXPECT_EQ(path.points[2].tags, 1U);
    auto curve = engine::spline::Curve::build(s::world_spline(r, l.by_name.at("garden_path")));
    ASSERT_TRUE(curve.has_value());
    const engine::spline::Frame mid = engine::spline::up_locked_frame(curve->sample(2.5F));
    const glm::vec3 gate = mid.position - mid.right * 2.0F;
    for (const glm::vec3& p : world_positions(r, l.by_name.at("hedge_row"))) {
        EXPECT_GT(glm::distance(glm::vec2(p.x, p.z), glm::vec2(gate.x, gate.z)), 0.6F);
    }

    // The cut-out around the well.
    const glm::vec3 well(r.get<s::Transform>(l.by_name.at("well")).world[3]);
    for (const glm::vec3& p : world_positions(r, l.by_name.at("flower_band"))) {
        EXPECT_GT(glm::distance(glm::vec2(p.x, p.z), glm::vec2(well.x, well.z)), 1.3F);
    }
    // The brushed patch stays off the path (half width 1.25 + 0.25 margin).
    for (const glm::vec3& p : world_positions(r, l.by_name.at("wildflowers"))) {
        EXPECT_GT(engine::spline::closest_point(*curve, p, true)->gap, 1.45F);
    }
    // Moss only on the wall's top (wall centre y 0.4, half height 0.4).
    for (const glm::vec3& p : world_positions(r, l.by_name.at("wall_moss"))) EXPECT_NEAR(p.y, 0.8F, 1e-4F);
}

} // namespace
} // namespace quat::test
