#include "engine/scene/weather_api.hpp"

#include <cmath>
#include <string>

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/weather_json.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/weather_transition.hpp"

namespace engine::scene {

namespace {

using json = nlohmann::json;
namespace w = weather;

[[nodiscard]] std::unexpected<core::Error> fail(std::string message) {
    return std::unexpected(core::Error{std::move(message)});
}

[[nodiscard]] w::WeatherState current(const entt::registry& r, entt::entity e) {
    return e != entt::null ? r.get<w::WeatherState>(e) : w::WeatherState{};
}

} // namespace

json weather_report(const entt::registry& registry) {
    const entt::entity e = w::find_weather(registry);
    json out = {{"present", e != entt::null},
                {"entity", e != entt::null ? json(entt::to_integral(e)) : json(nullptr)},
                {"weather", encode_weather(current(registry, e))}};
    if (e != entt::null) {
        if (const auto* tr = registry.try_get<w::WeatherTransition>(e)) {
            out["transition"] = {{"duration_s", tr->duration_s},
                                 {"elapsed_s", tr->elapsed_s},
                                 {"target", encode_weather(tr->to)}};
        }
    }
    return out;
}

std::expected<entt::entity, core::Error> set_weather(Scene& scene, const json& params) {
    if (!params.is_object() && !params.is_null()) return fail("expected an object of weather fields");
    entt::registry& r = scene.registry();
    const entt::entity existing = w::find_weather(r);

    json fields = params.is_null() ? json::object() : params;
    bool reset = false;
    if (const auto it = fields.find("reset"); it != fields.end()) {
        if (!it->is_boolean()) return fail("reset: expected true or false");
        reset = it->get<bool>();
        fields.erase(it);
    }
    double transition_s = 0.0;
    if (const auto it = fields.find("transition_s"); it != fields.end()) {
        const double v = it->is_number() ? it->get<double>() : -1.0;
        if (!std::isfinite(v) || v < 0.0 || v > k_max_weather_transition_s) {
            return fail("transition_s: expected seconds in [0, " +
                        std::to_string(static_cast<int>(k_max_weather_transition_s)) + "]");
        }
        transition_s = v;
        fields.erase(it);
    }
    // Decode completely before changing anything.
    const w::WeatherState live = current(r, existing);
    w::WeatherState target = reset ? w::WeatherState{} : live;
    if (auto ok = apply_weather_json(target, fields, /*strict=*/true, "weather"); !ok) {
        return std::unexpected(ok.error());
    }
    const entt::entity e = existing != entt::null ? existing : scene.create_entity("Weather");
    if (transition_s > 0.0) {
        // The fields the request names move; the live state keeps the rest
        // (a reset names every field).
        w::WeatherFieldMask mask;
        const auto table = w::weather_fields();
        for (std::size_t i = 0; i < table.size() && i < w::k_max_weather_fields; ++i) {
            if (reset || fields.contains(std::string(table[i].name))) mask.set(i);
        }
        r.emplace_or_replace<w::WeatherState>(e, live);
        r.emplace_or_replace<w::WeatherTransition>(
            e, w::make_transition(live, target, mask, static_cast<float>(transition_s)));
    } else {
        r.emplace_or_replace<w::WeatherState>(e, target);
        r.remove<w::WeatherTransition>(e);
    }
    return e;
}

void request_lightning(entt::registry& registry, const LightningRequest& request) {
    registry.emplace<LightningRequest>(registry.create(), request);
}

} // namespace engine::scene
