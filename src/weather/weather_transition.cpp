#include "engine/weather/weather_transition.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include <entt/entity/registry.hpp>

#include "engine/weather/precipitation.hpp"

namespace engine::weather {

namespace {

[[nodiscard]] float lerp_heading(float a_deg, float b_deg, float t) {
    float d = std::fmod(b_deg - a_deg, 360.0F);
    if (d > 180.0F) d -= 360.0F;
    if (d < -180.0F) d += 360.0F;
    float h = a_deg + d * t;
    if (h > 180.0F) h -= 360.0F;
    if (h < -180.0F) h += 360.0F;
    return h;
}

} // namespace

float weather_ease(float t) {
    const float x = std::clamp(std::isfinite(t) ? t : 1.0F, 0.0F, 1.0F);
    return x * x * (3.0F - 2.0F * x);
}

float transition_progress(const WeatherTransition& tr) {
    if (!(tr.duration_s > 0.0F)) return 1.0F;
    return weather_ease(tr.elapsed_s / tr.duration_s);
}

WeatherState blend_weather(const WeatherState& from, const WeatherState& to,
                           const WeatherFieldMask& mask, float eased) {
    WeatherState out = from;
    WeatherState a = from;
    WeatherState b = to;
    const auto fields = weather_fields();
    for (std::size_t i = 0; i < fields.size() && i < k_max_weather_fields; ++i) {
        if (!mask.test(i)) continue;
        const WeatherFieldDesc& d = fields[i];
        const WeatherFieldRef ro = d.ref(out);
        const WeatherFieldRef ra = d.ref(a);
        const WeatherFieldRef rb = d.ref(b);
        if (ro.f != nullptr) {
            *ro.f = d.name == std::string_view("wind_dir_deg")
                        ? lerp_heading(*ra.f, *rb.f, eased)
                        : *ra.f + (*rb.f - *ra.f) * eased;
        } else if (ro.b != nullptr) {
            *ro.b = *rb.b;
        } else if (ro.p != nullptr) {
            *ro.p = eased < 0.5F ? *ra.p : *rb.p;
        }
    }
    return out;
}

WeatherTransition make_transition(const WeatherState& current, const WeatherState& target,
                                  const WeatherFieldMask& fields, float duration_s) {
    WeatherTransition t;
    t.from = sanitized(current);
    t.to = sanitized(target);
    t.fields = fields;
    t.duration_s = std::isfinite(duration_s) ? std::max(duration_s, 0.0F) : 0.0F;
    return t;
}

bool advance_transition(WeatherState& state, WeatherTransition& tr, float dt) {
    if (dt > 0.0F) tr.elapsed_s += dt;
    const float e = transition_progress(tr);
    // The fields that move come from the from -> to blend; the rest keep the
    // live state (accumulation may be changing them).
    WeatherState moving = blend_weather(tr.from, tr.to, tr.fields, e);
    const auto fields = weather_fields();
    for (std::size_t i = 0; i < fields.size() && i < k_max_weather_fields; ++i) {
        if (!tr.fields.test(i)) continue;
        const WeatherFieldRef ro = fields[i].ref(state);
        const WeatherFieldRef rm = fields[i].ref(moving);
        if (ro.f != nullptr) *ro.f = *rm.f;
        if (ro.b != nullptr) *ro.b = *rm.b;
        if (ro.p != nullptr) *ro.p = *rm.p;
    }
    return e >= 1.0F;
}

float transition_snow_share(const WeatherState& state, const WeatherTransition* tr) {
    const WeatherState s = sanitized(state);
    if (tr == nullptr) return snow_share(s.precipitation_type, s.temperature_c);
    const float e = transition_progress(*tr);
    // Each end at the live temperature: the type is what blends.
    const float a = snow_share(tr->from.precipitation_type, s.temperature_c);
    const float b = snow_share(tr->to.precipitation_type, s.temperature_c);
    const bool type_moves = tr->from.precipitation_type != tr->to.precipitation_type;
    return type_moves ? a + (b - a) * e : snow_share(s.precipitation_type, s.temperature_c);
}

float frame_snow_share(const entt::registry& registry) {
    for (const auto [e, state] : registry.view<const WeatherState>().each()) {
        return transition_snow_share(state, registry.try_get<WeatherTransition>(e));
    }
    return 0.0F;
}

} // namespace engine::weather
