// The ocean's scene systems (ROADMAP R16.1): its clock, the resolved sea
// state the renderer draws, and the per-tick surface buoyancy floats on
// (the hulls themselves: ocean_buoyancy.cpp, R16.2). See
// include/engine/scene/ocean.hpp.

#include "engine/scene/ocean.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <entt/entity/registry.hpp>

#include "engine/physics/physics_world.hpp"
#include "geometry/det_math.hpp"
#include "engine/scene/components.hpp"
#include "engine/weather/weather_state.hpp"
#include "ocean_buoyancy.hpp"

namespace engine::scene {

namespace {

double wrap_time(double t) {
    const double r = std::fmod(t, water::k_ocean_repeat_s);
    return r < 0.0 ? r + water::k_ocean_repeat_s : r;
}

float quantise(float v, float step) { return std::round(v / step) * step; }

std::optional<glm::vec2> weather_wind(const entt::registry& r) {
    const entt::entity w = weather::find_weather(r);
    if (w == entt::null) return std::nullopt;
    const weather::WeatherState s = weather::sanitized(r.get<weather::WeatherState>(w));
    return glm::vec2(s.wind_speed, s.wind_dir_deg);
}

OceanRuntime& runtime(entt::registry& r, entt::entity e) {
    if (auto* rt = r.try_get<OceanRuntime>(e)) return *rt;
    return r.emplace<OceanRuntime>(e);
}

float sea_level(const entt::registry& r, entt::entity e) {
    const auto* t = r.try_get<Transform>(e);
    return t != nullptr ? t->world[3].y : 0.0F;
}

// The CPU reference for the ocean's current sea state: rebuilt (a new
// object) only when the sea state changed; null for an invalid layout.
std::shared_ptr<const water::OceanReference> current_reference(entt::registry& r, entt::entity e) {
    const water::OceanSurfaceParams params = ocean_surface(r.get<Ocean>(e), weather_wind(r));
    OceanRuntime& rt = runtime(r, e);
    if (rt.reference && water::same_surface(rt.reference->params(), params)) return rt.reference;
    auto ref = std::make_shared<water::OceanReference>();
    if (!ref->configure(params)) {
        rt.reference.reset();
        return nullptr;
    }
    rt.reference = std::move(ref);
    return rt.reference;
}

// A snapshot for queries at the clock's time, every cascade. Prepared once
// per sea state and clock time: per-object queries in a frame (Lua's
// ocean.height) share it, and rows resolve on demand.
water::OceanSnapshot* prepared_snapshot(entt::registry& r, entt::entity e, bool velocity = false) {
    const std::shared_ptr<const water::OceanReference> ref = current_reference(r, e);
    if (!ref) return nullptr;
    OceanRuntime& rt = runtime(r, e);
    if (!rt.snapshot) rt.snapshot = std::make_shared<water::OceanSnapshot>();
    if (rt.snapshot_reference != ref || rt.snapshot->time_s() != rt.time_s ||
        rt.snapshot->cascade_count() != water::k_ocean_cascades || (velocity && !rt.snapshot->has_velocity())) {
        rt.snapshot->prepare(*ref, rt.time_s, water::k_ocean_cascades, velocity);
        rt.snapshot_reference = ref;
    }
    return rt.snapshot.get();
}

} // namespace

float ocean_wave_extent_m(const OceanFrame& ocean) {
    const float hs = water::significant_height(ocean.surface.spectrum);
    return 1.5F * hs * (1.0F + ocean.surface.choppiness) + 0.5F;
}

entt::entity find_ocean(const entt::registry& registry) {
    for (const entt::entity e : registry.view<const Ocean>()) return e;
    return entt::null;
}

water::OceanSurfaceParams ocean_surface(const Ocean& o, std::optional<glm::vec2> wind) {
    water::OceanSurfaceParams p;
    float speed = o.wind_speed;
    float dir_deg = o.wind_dir_deg;
    if (o.wind_from_weather && wind) {
        speed = wind->x;
        dir_deg = wind->y;
    }
    speed = std::max(quantise(speed, k_ocean_wind_step_ms), 0.0F);
    dir_deg = quantise(dir_deg, k_ocean_wind_step_deg);
    // The heading feeds the CPU reference (h0's spreading): det_math, not
    // libm, so every platform builds the same spectrum (R16.1.4).
    double sin_dir = 0.0;
    double cos_dir = 1.0;
    geometry::det::sincos(geometry::det::radians(static_cast<double>(dir_deg)), sin_dir, cos_dir);
    p.spectrum.wind_speed = speed;
    p.spectrum.wind_direction = glm::vec2(static_cast<float>(cos_dir), static_cast<float>(sin_dir));
    p.spectrum.fetch_m = o.fetch_km * 1000.0F;
    p.spectrum.depth_m = o.depth_m;
    p.spectrum.peak_enhancement = o.peak_enhancement;
    p.spectrum.swell = o.swell;
    p.spectrum.amplitude_scale = o.amplitude;
    p.spectrum.seed = o.seed;
    p.layout.resolution = o.resolution;
    p.layout.patch_m = {o.cascade_m.x, o.cascade_m.y, o.cascade_m.z};
    p.choppiness = o.choppiness;
    return p;
}

std::optional<OceanFrame> frame_ocean(const entt::registry& r) {
    const entt::entity e = find_ocean(r);
    if (e == entt::null) return std::nullopt;
    const Ocean& o = r.get<Ocean>(e);
    if (!o.enabled) return std::nullopt;
    // A hidden ocean (E8.4b) is not drawn; its waves still drive buoyancy
    // (find_ocean) until it is disabled.
    if (r.all_of<Hidden>(e)) return std::nullopt;
    OceanFrame f;
    f.surface = ocean_surface(o, weather_wind(r));
    if (!water::valid_layout(f.surface.layout)) return std::nullopt;
    f.sea_level = sea_level(r, e);
    const auto* rt = r.try_get<OceanRuntime>(e);
    // Drawn at the frame's time: the physics clock plus the time it has not
    // simulated yet (a smooth wave at any refresh rate; physics still sees
    // whole ticks only).
    f.time_s = rt != nullptr ? wrap_time(rt->time_s + static_cast<double>(rt->render_lead_s)) : 0.0;
    f.look = o;
    // Hull foam (R16.3): stamps made at the last physics tick (the surface
    // applies wake_foam as a gain after the map, so above 1 full churn
    // still brightens); older ones (physics stopped, the body left the
    // water) are dropped. wake_foam 0 makes none.
    if (rt != nullptr && o.wake_foam > 0.0F) {
        for (const auto [be, brt] : r.view<const BuoyancyRuntime>().each()) {
            if (brt.wake.empty()) continue;
            double age = rt->time_s - brt.wake_time_s;
            if (age < 0.0) age += water::k_ocean_repeat_s; // the clock wrapped
            if (age > 0.1) continue;
            water::add_wake_body(f.wake, brt.wake);
        }
    }
    return f;
}

std::optional<float> ocean_height_at(entt::registry& r, glm::vec2 xz) {
    const auto h = ocean_heights_at(r, std::span(&xz, 1));
    if (!h) return std::nullopt;
    return h->front();
}

std::optional<std::vector<float>> ocean_heights_at(entt::registry& r, std::span<const glm::vec2> xz) {
    const entt::entity e = find_ocean(r);
    if (e == entt::null || !r.get<Ocean>(e).enabled) return std::nullopt;
    water::OceanSnapshot* snap = prepared_snapshot(r, e);
    if (snap == nullptr) return std::nullopt;
    const float level = sea_level(r, e);
    std::vector<float> out;
    out.reserve(xz.size());
    for (const glm::vec2 p : xz) out.push_back(level + snap->height(p));
    return out;
}

std::optional<std::vector<glm::vec3>> ocean_velocities_at(entt::registry& r, std::span<const glm::vec2> xz) {
    const entt::entity e = find_ocean(r);
    if (e == entt::null || !r.get<Ocean>(e).enabled) return std::nullopt;
    water::OceanSnapshot* snap = prepared_snapshot(r, e, true);
    if (snap == nullptr) return std::nullopt;
    std::vector<glm::vec3> out;
    out.reserve(xz.size());
    for (const glm::vec2 p : xz) out.push_back(snap->velocity_at_source(snap->source(p)));
    return out;
}

void ocean_physics_frame(entt::registry& r, float pending_s) {
    const entt::entity e = find_ocean(r);
    if (e == entt::null) return;
    OceanRuntime& rt = runtime(r, e);
    rt.physics_clock = true;
    // PhysicsWorld drops a long frame's backlog to under one tick, but a
    // full-budget frame plus the carried remainder can leave just over one
    // (float rounding at the step cap): never draw more than a tick ahead.
    rt.render_lead_s = std::clamp(pending_s, 0.0F, physics::PhysicsWorld::fixed_timestep);
}

void ocean_system(entt::registry& r, float dt) {
    const entt::entity e = find_ocean(r);
    if (e == entt::null) return;
    OceanRuntime& rt = runtime(r, e);
    // While physics runs it owns the clock (its ticks advance it in
    // ocean_buoyancy_step), on frames with no tick too: the wave time is then
    // the simulated physics time, whatever the frame rate. Otherwise (edit
    // mode, no physics) the frame's simulated time drives it.
    if (!rt.physics_clock) {
        rt.time_s = wrap_time(rt.time_s + static_cast<double>(dt));
        rt.render_lead_s = 0.0F;
    }
    rt.physics_clock = false;
}

void ocean_buoyancy_step(entt::registry& r, physics::PhysicsWorld& world, float step_dt) {
    const entt::entity e = find_ocean(r);
    if (e == entt::null) return;
    const Ocean& ocean = r.get<Ocean>(e);
    auto bodies = r.view<const Buoyancy, const RigidBody>();
    const std::shared_ptr<const water::OceanReference> ref =
        ocean.enabled && bodies.begin() != bodies.end() ? current_reference(r, e) : nullptr;
    OceanRuntime& rt = runtime(r, e);
    const double next_time = wrap_time(rt.time_s + static_cast<double>(step_dt));
    if (ref) {
        const int cascades = std::clamp(ocean.physics_cascades, 1, water::k_ocean_cascades);
        // The orbital velocity (R16.3) only when a body drags through it.
        bool velocity = false;
        for (auto [be, b, rb] : bodies.each()) velocity = velocity || b.wave_relative;
        if (!rt.prefetch) rt.prefetch = std::make_shared<water::OceanPrefetcher>();
        water::OceanSnapshot& snap = rt.prefetch->acquire(ref, rt.time_s, cascades, velocity);
        std::vector<water::OceanPrefetcher::Region> regions;
        float_bodies(r, world, ocean, rt, snap, sea_level(r, e), step_dt, regions);
        // Prepare the next tick's surface while this tick steps. The rows the
        // choppy displacement can reach: crests move sideways by about the
        // significant wave height times the choppiness.
        const float margin = 1.0F + ref->params().choppiness * water::significant_height(ref->params().spectrum);
        rt.prefetch->request(ref, next_time, cascades, std::move(regions), margin, velocity);
    }
    rt.time_s = next_time;
}

} // namespace engine::scene
