#include "engine/scene/weather_api.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>
#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/scene_changes.hpp"
#include "engine/scene/season.hpp"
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
    double transition_s = 0.0;
    {
        // The control fields; the rest are weather fields (decoded below).
        core::JsonFields f(fields, "", /*strict=*/false);
        f.boolean("reset", reset).number("transition_s", transition_s, 0.0, k_max_weather_transition_s);
        if (auto ok = f.finish(); !ok) return std::unexpected(ok.error());
    }
    fields.erase("reset");
    fields.erase("transition_s");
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
    // A hand-set weather holds: the season's climate stops driving it (and
    // would otherwise overwrite a transition every tick) until
    // season.set {weather_auto: true} (R25.1).
    if (const entt::entity s = find_season(r); s != entt::null) {
        r.get<SeasonState>(s).weather_auto = false;
    }
    mark_environment_changed(r); // a direct write: report it to subscribers (A11.2)
    return e;
}

namespace {

// The strike queue in the registry's context (issue #259): not an entity, so
// scene saves and Play snapshots never see it.
struct LightningQueue {
    std::vector<LightningRequest> pending;
};

} // namespace

void request_lightning(entt::registry& registry, const LightningRequest& request) {
    registry.ctx().emplace<LightningQueue>().pending.push_back(request);
}

std::vector<LightningRequest> take_lightning_requests(entt::registry& registry) {
    auto* queue = registry.ctx().find<LightningQueue>();
    if (queue == nullptr) return {};
    return std::exchange(queue->pending, {});
}

void discard_lightning_requests(entt::registry& registry) {
    if (auto* queue = registry.ctx().find<LightningQueue>()) queue->pending.clear();
}

std::span<const LightningRequest> pending_lightning_requests(const entt::registry& registry) {
    const auto* queue = registry.ctx().find<LightningQueue>();
    if (queue == nullptr) return {};
    return queue->pending;
}

std::uint32_t fresh_lightning_seed() {
    // splitmix64 over a call counter and the clock: distinct per call,
    // distinct per run.
    static std::atomic<std::uint64_t> calls{0};
    std::uint64_t z = static_cast<std::uint64_t>(
                          std::chrono::steady_clock::now().time_since_epoch().count()) +
                      0x9E3779B97F4A7C15ULL * (calls.fetch_add(1, std::memory_order_relaxed) + 1);
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    z ^= z >> 31U;
    return static_cast<std::uint32_t>(z >> 32U);
}

} // namespace engine::scene
