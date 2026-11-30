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

// 4 sqrt(m0) of the 1D (TMA-corrected) JONSWAP spectrum, by Simpson's rule
// on a logarithmic frequency grid around the peak.
float significant_height(const water::OceanSpectrumParams& p) {
    const float wp = water::jonswap_peak_omega(p.wind_speed, p.fetch_m);
    constexpr int n = 512; // even
    const double a = std::log(0.2 * wp);
    const double b = std::log(12.0 * wp);
    const double h = (b - a) / n;
    double sum = 0.0;
    for (int i = 0; i <= n; ++i) {
        const double o = std::exp(a + i * h);
        const double f = water::jonswap(p, static_cast<float>(o)) * o; // d omega = omega d ln omega
        sum += f * (i == 0 || i == n ? 1.0 : (i % 2 == 1 ? 4.0 : 2.0));
    }
    const double m0 = sum * h / 3.0;
    return static_cast<float>(4.0 * std::sqrt(m0)) * p.amplitude_scale;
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
    if (e != entt::null) out["entity"] = static_cast<std::uint32_t>(entt::to_integral(e));
    const auto* t = e != entt::null ? r.try_get<Transform>(e) : nullptr;
    out["sea_level"] = t != nullptr ? t->world[3].y : 0.0F;
    const auto* rt = e != entt::null ? r.try_get<OceanRuntime>(e) : nullptr;
    out["time_s"] = rt != nullptr ? rt->time_s : 0.0;
    const water::OceanSurfaceParams s = ocean_surface(o, weather_wind(r));
    out["effective_wind_speed"] = s.spectrum.wind_speed;
    out["effective_wind_dir_deg"] =
        glm::degrees(std::atan2(s.spectrum.wind_direction.y, s.spectrum.wind_direction.x));
    out["significant_height_m"] = significant_height(s.spectrum);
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

std::expected<Json, core::Error> ocean_heights(Scene& scene, const Json& params) {
    entt::registry& r = scene.registry();
    core::JsonFields f(params, "");
    float x = 0.0F;
    float z = 0.0F;
    const bool single = f.has("x") || f.has("z");
    f.number("x", x, -1.0e6F, 1.0e6F);
    f.number("z", z, -1.0e6F, 1.0e6F);
    std::vector<glm::vec2> points;
    if (const Json* p = f.raw("points"); p != nullptr) {
        if (!p->is_array() || p->size() > k_max_points) {
            f.fail("points", "expected an array of at most 1024 [x, z] pairs");
        } else {
            for (const Json& q : *p) {
                if (!q.is_array() || q.size() != 2 || !q[0].is_number() || !q[1].is_number() ||
                    !std::isfinite(q[0].get<double>()) || !std::isfinite(q[1].get<double>())) {
                    f.fail("points", "expected each point as [x, z] with finite numbers");
                    break;
                }
                points.emplace_back(static_cast<float>(q[0].get<double>()),
                                    static_cast<float>(q[1].get<double>()));
            }
        }
    }
    if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    const bool many = params.contains("points");
    if (single == many) return fail("give either x and z, or points");
    if (single && (!params.contains("x") || !params.contains("z"))) return fail("give both x and z");
    const entt::entity e = find_ocean(r);
    if (e == entt::null) return fail("the scene has no ocean (add one with ocean.set)");
    if (!r.get<Ocean>(e).enabled) return fail("the ocean is disabled");
    if (single) points.emplace_back(x, z);
    const std::optional<std::vector<float>> h = ocean_heights_at(r, points);
    if (!h) return fail("the ocean's cascade layout is invalid");
    if (single) return Json{{"height", h->front()}};
    return Json{{"heights", *h}};
}

} // namespace engine::scene
