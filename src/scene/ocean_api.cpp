// Ocean control surface — see include/engine/scene/ocean_api.hpp.

#include "engine/scene/ocean_api.hpp"

#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/scene/component_json.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/ocean.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"
#include "engine/water/ocean_spectrum.hpp"
#include "engine/weather/weather_state.hpp"

namespace engine::scene {

namespace {

using Json = nlohmann::json;

constexpr std::size_t k_max_points = 1024;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

std::optional<glm::vec2> weather_wind(const entt::registry& r) {
    const entt::entity w = weather::find_weather(r);
    if (w == entt::null) return std::nullopt;
    const weather::WeatherState s = weather::sanitized(r.get<weather::WeatherState>(w));
    return glm::vec2(s.wind_speed, s.wind_dir_deg);
}

} // namespace

Json ocean_report(const entt::registry& r) {
    const entt::entity e = find_ocean(r);
    Json out;
    if (e != entt::null) {
        out = encode_components(r, e)["ocean"];
    } else {
        entt::registry scratch;
        const entt::entity tmp = scratch.create();
        scratch.emplace<Ocean>(tmp);
        out = encode_components(scratch, tmp)["ocean"];
    }
    const Ocean o = e != entt::null ? r.get<Ocean>(e) : Ocean{};
    out["in_scene"] = e != entt::null;
    out["entity"] = e != entt::null ? Json(static_cast<std::uint32_t>(entt::to_integral(e))) : Json(nullptr);
    const auto* t = e != entt::null ? r.try_get<Transform>(e) : nullptr;
    out["sea_level"] = t != nullptr ? t->world[3].y : 0.0F;
    const auto* rt = e != entt::null ? r.try_get<OceanRuntime>(e) : nullptr;
    out["time_s"] = rt != nullptr ? rt->time_s : 0.0;
    const water::OceanSurfaceParams s = ocean_surface(o, weather_wind(r));
    out["effective_wind_speed"] = s.spectrum.wind_speed;
    out["effective_wind_dir_deg"] =
        glm::degrees(std::atan2(s.spectrum.wind_direction.y, s.spectrum.wind_direction.x));
    out["significant_height_m"] = water::significant_height(s.spectrum);
    out["peak_period_s"] = 2.0F * std::numbers::pi_v<float> /
                           water::jonswap_peak_omega(s.spectrum.wind_speed, s.spectrum.fetch_m);
    return out;
}

std::expected<void, core::Error> set_ocean(Scene& scene, const Json& params) {
    if (!params.is_object()) return fail("expected an object of ocean fields");
    entt::registry& r = scene.registry();
    Json fields = params;
    std::optional<float> level;
    if (fields.contains("sea_level")) {
        const Json& v = fields["sea_level"];
        if (!v.is_number() || !std::isfinite(v.get<double>()) || std::abs(v.get<double>()) > 1.0e5) {
            return fail("sea_level: expected a finite number within +-100000 m");
        }
        level = static_cast<float>(v.get<double>());
        fields.erase("sea_level");
    }
    // Validate on a scratch copy first: all or nothing.
    entt::entity e = find_ocean(r);
    {
        entt::registry scratch;
        const entt::entity tmp = scratch.create();
        scratch.emplace<Ocean>(tmp, e != entt::null ? r.get<Ocean>(e) : Ocean{});
        if (auto ok = apply_component(scratch, tmp, "ocean", fields, true); !ok) {
            return std::unexpected(ok.error());
        }
    }
    if (e == entt::null) {
        e = scene.create_entity("ocean");
        r.emplace<Ocean>(e);
    }
    if (auto ok = apply_component(r, e, "ocean", fields, true); !ok) return std::unexpected(ok.error());
    if (level) {
        auto& t = r.get_or_emplace<Transform>(e);
        t.local[3].y = *level;
        t.world[3].y = *level;
        mark_component_changed(r, e, "transform");
    }
    return {};
}

namespace {

// The points of an ocean.height / ocean.velocity request: {x, z} (single)
// or {points: [[x, z], ...]} (at most k_max_points), each within +-1e6 m.
struct OceanPoints {
    std::vector<glm::vec2> points;
    bool                   single = false;
};

std::expected<OceanPoints, core::Error> ocean_points(entt::registry& r, const Json& params) {
    core::JsonFields f(params, "");
    float x = 0.0F;
    float z = 0.0F;
    OceanPoints out;
    out.single = f.has("x") || f.has("z");
    f.number("x", x, -1.0e6F, 1.0e6F);
    f.number("z", z, -1.0e6F, 1.0e6F);
    f.vec2_list("points", out.points, k_max_points, -1.0e6F, 1.0e6F, "x", "z");
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    const auto pts = params.find("points");
    const bool many = pts != params.end() && !pts->is_null(); // null == absent
    if (out.single == many) return fail("give either x and z, or points");
    if (out.single && (!params.contains("x") || !params.contains("z"))) return fail("give both x and z");
    const entt::entity e = find_ocean(r);
    if (e == entt::null) return fail("the scene has no ocean (add one with ocean.set)");
    if (!r.get<Ocean>(e).enabled) return fail("the ocean is disabled");
    if (out.single) out.points.emplace_back(x, z);
    return out;
}

} // namespace

std::expected<Json, core::Error> ocean_heights(Scene& scene, const Json& params) {
    entt::registry& r = scene.registry();
    auto req = ocean_points(r, params);
    if (!req) return std::unexpected(req.error());
    const std::optional<std::vector<float>> h = ocean_heights_at(r, req->points);
    if (!h) return fail("the ocean's cascade layout is invalid");
    if (req->single) return Json{{"height", h->front()}};
    return Json{{"heights", *h}};
}

std::expected<Json, core::Error> ocean_velocities(Scene& scene, const Json& params) {
    entt::registry& r = scene.registry();
    auto req = ocean_points(r, params);
    if (!req) return std::unexpected(req.error());
    const std::optional<std::vector<glm::vec3>> u = ocean_velocities_at(r, req->points);
    if (!u) return fail("the ocean's cascade layout is invalid");
    const auto vec = [](const glm::vec3& v) { return Json::array({v.x, v.y, v.z}); };
    if (req->single) return Json{{"velocity", vec(u->front())}};
    Json list = Json::array();
    for (const glm::vec3& v : *u) list.push_back(vec(v));
    return Json{{"velocities", std::move(list)}};
}

std::expected<Json, core::Error> buoyancy_report(const entt::registry& r, entt::entity e) {
    if (!r.valid(e) || !r.all_of<Buoyancy>(e)) return fail("the entity has no buoyancy component");
    const auto vec = [](const glm::vec3& v) { return Json::array({v.x, v.y, v.z}); };
    const auto* rt = r.try_get<BuoyancyRuntime>(e);
    Json out;
    out["simulated"] = rt != nullptr && rt->built;
    if (rt == nullptr || !rt->built) {
        out["hull"] = nullptr;
        return out;
    }
    out["step"] = rt->step;
    out["hull"] = {{"triangles", rt->hull.indices.size() / 3},
                   {"vertices", rt->hull.vertices.size()},
                   {"volume_m3", rt->hull.volume},
                   {"area_m2", rt->hull.area},
                   {"length_m", rt->hull.length}};
    const water::HullForces& f = rt->forces;
    out["submerged_volume_m3"] = f.submerged_volume;
    out["submerged_fraction"] = f.submerged_fraction;
    out["wetted_area_m2"] = f.wetted_area;
    out["centre_of_buoyancy"] = vec(f.centre_of_buoyancy);
    out["hydrostatic_force"] = vec(f.hydrostatic_force);
    out["drag_force"] = vec(f.drag_force);
    out["slamming_force"] = vec(f.slamming_force);
    out["water_velocity"] = vec(f.water_velocity);
    out["added_mass_kg"] = rt->added_mass;
    out["force"] = vec(rt->applied_force);
    out["torque"] = vec(rt->applied_torque);
    return out;
}

} // namespace engine::scene
