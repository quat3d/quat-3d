// weather.get / weather.set (ROADMAP R13.1): the scene's weather singleton.

#include <cmath>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/weather_api.hpp"
#include "engine/scene/weather_json.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/wind_field.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t k_max_wind_points = 1024;

// The scene's weather, or the defaults the renderer uses when it has none.
[[nodiscard]] weather::WeatherState current(const entt::registry& r, entt::entity e) {
    return e != entt::null ? r.get<weather::WeatherState>(e) : weather::WeatherState{};
}

RpcResult weather_get(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    bool schema = false;
    f.boolean("schema", schema);
    const Json* points = f.raw("wind_at");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());

    std::vector<glm::vec3> query;
    if (points != nullptr && !points->is_null()) {
        if (!points->is_array() || points->size() > k_max_wind_points) {
            return bad_params("wind_at: expected an array of at most " +
                              std::to_string(k_max_wind_points) + " [x, y, z] points");
        }
        for (std::size_t i = 0; i < points->size(); ++i) {
            glm::vec3 p{};
            if (!core::JsonFields::read_vec3((*points)[i], p)) {
                return bad_params("wind_at[" + std::to_string(i) +
                                  "]: expected [x, y, z] (finite numbers; y = height above the "
                                  "ground in metres)");
            }
            query.push_back(p);
        }
    }

    const entt::registry& r = ctx.scene->registry();
    const entt::entity e = weather::find_weather(r);
    const weather::WeatherState state = current(r, e);
    Json out = {{"present", e != entt::null},
                {"entity", e != entt::null ? entity_json(e) : Json(nullptr)},
                {"weather", scene::encode_weather(state)}};
    if (!query.empty()) {
        // The renderer's clock when the application has one, so the answer
        // matches what the grass shows this frame.
        const weather::WindAdvection clock =
            ctx.services.wind_clock ? ctx.services.wind_clock() : weather::WindAdvection{};
        const weather::WindFieldParams field = weather::wind_field_params(state, clock);
        Json winds = Json::array();
        for (const glm::vec3& p : query) {
            const weather::WindSample s = weather::sample_wind(field, {p.x, p.z});
            winds.push_back(vec3_json(s.velocity * weather::wind_profile(p.y)));
        }
        out["wind_at"] = std::move(winds);
    }
    if (schema) out["schema"] = scene::weather_schema()["fields"];
    return out;
}

RpcResult weather_set(Context& ctx, const Json& params) {
    auto e = scene::set_weather(*ctx.scene, params);
    if (!e) return bad_params(e.error().message);
    Json out = weather_get(ctx, Json::object()).value_or(Json::object());
    const Json report = scene::weather_report(ctx.scene->registry());
    if (report.contains("transition")) out["transition"] = report["transition"];
    return out;
}

// weather.strike (R13.2): a lightning strike on the next rendered frame.
RpcResult weather_strike(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    double seed = 1.0;
    double distance = 0.0;
    f.number("seed", seed, 0.0, 4294967295.0);
    f.number("distance_m", distance, 0.0, 4000.0);
    const Json* bearing = f.raw("bearing");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    scene::LightningRequest req;
    req.seed = static_cast<std::uint32_t>(seed);
    req.distance_m = static_cast<float>(distance);
    if (bearing != nullptr && !bearing->is_null()) {
        glm::vec3 b{};
        glm::vec2 xz{};
        if (bearing->is_array() && bearing->size() == 2 && (*bearing)[0].is_number() &&
            (*bearing)[1].is_number()) {
            xz = {(*bearing)[0].get<float>(), (*bearing)[1].get<float>()};
        } else if (core::JsonFields::read_vec3(*bearing, b)) {
            xz = {b.x, b.z};
        } else {
            return bad_params("bearing: expected [x, z] (a world direction from the camera)");
        }
        if (!std::isfinite(xz.x) || !std::isfinite(xz.y) || glm::length(xz) < 1e-6F) {
            return bad_params("bearing: expected a non-zero, finite direction");
        }
        req.bearing = glm::normalize(xz);
    }
    scene::request_lightning(ctx.scene->registry(), req);
    return Json{{"queued", true}, {"seed", req.seed}};
}

} // namespace

void register_weather_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("weather.get",
                      "The scene's weather (defaults when it has none: present = false). "
                      "{schema: true} adds the field table; {wind_at: [[x, y, z], ...]} "
                      "(<= 1024; y = height above the ground) adds the wind velocity there.",
                      [ctx](const Json& p) { return weather_get(*ctx, p); });
    server.add_method("weather.set",
                      "Merge weather fields (see weather.get schema), creating the scene's "
                      "weather entity if needed; {reset: true} starts from the defaults, "
                      "{transition_s: s} eases the named fields there over s seconds. "
                      "Returns weather.get (plus the running transition).",
                      [ctx](const Json& p) { return weather_set(*ctx, p); });
    server.add_method("weather.strike",
                      "A lightning strike on the next frame: {seed?, bearing?: [x, z] from the "
                      "camera, distance_m?: <= 4000}; thunder follows at the speed of sound.",
                      [ctx](const Json& p) { return weather_strike(*ctx, p); });
}

} // namespace engine::remote::world
