// The ocean's scene systems (ROADMAP R16.1): its clock, the resolved sea
// state the renderer draws, and buoyancy on the CPU reference. See
// include/engine/scene/ocean.hpp.

#include "engine/scene/ocean.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include <entt/entity/registry.hpp>
#include <glm/gtc/quaternion.hpp>

#include "engine/physics/physics_world.hpp"
#include "geometry/det_math.hpp"
#include "engine/scene/components.hpp"
#include "engine/weather/weather_state.hpp"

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
water::OceanSnapshot* prepared_snapshot(entt::registry& r, entt::entity e) {
    const std::shared_ptr<const water::OceanReference> ref = current_reference(r, e);
    if (!ref) return nullptr;
    OceanRuntime& rt = runtime(r, e);
    if (!rt.snapshot) rt.snapshot = std::make_shared<water::OceanSnapshot>();
    if (rt.snapshot_reference != ref || rt.snapshot->time_s() != rt.time_s ||
        rt.snapshot->cascade_count() != water::k_ocean_cascades) {
        rt.snapshot->prepare(*ref, rt.time_s, water::k_ocean_cascades);
        rt.snapshot_reference = ref;
    }
    return rt.snapshot.get();
}

} // namespace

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
        if (!rt.prefetch) rt.prefetch = std::make_shared<water::OceanPrefetcher>();
        water::OceanSnapshot& snap = rt.prefetch->acquire(ref, rt.time_s, cascades);
        const float level = sea_level(r, e);
        const glm::vec3 gravity = world.gravity();
        const float density = std::max(ocean.density_kg_m3, 0.0F);
        std::vector<water::OceanPrefetcher::Region> regions;
        for (auto [be, b, rb] : bodies.each()) {
            if (rb.body == physics::PhysicsWorld::invalid_body || !world.is_dynamic(rb.body)) continue;
            const std::optional<physics::PhysicsWorld::BodyState> st = world.body_state(rb.body);
            if (!st) continue;
            const int n = std::clamp(b.samples, 1, 8);
            constexpr int ny = 2;
            const glm::vec3 half = glm::max(b.half_extents, glm::vec3(1e-3F));
            const glm::vec3 cell = 2.0F * half / glm::vec3(static_cast<float>(n), ny, static_cast<float>(n));
            const float cells = static_cast<float>(n * n * ny);
            const float cell_volume = 8.0F * half.x * half.y * half.z / cells * std::max(b.volume_scale, 0.0F);
            const glm::mat3 rot = glm::mat3_cast(st->rotation);
            // The cell's vertical half-extent once rotated.
            const float ey = 0.5F * (std::abs(rot[0].y) * cell.x + std::abs(rot[1].y) * cell.y +
                                     std::abs(rot[2].y) * cell.z);
            const float cell_mass = st->mass / cells;
            glm::vec3 force(0.0F);
            glm::vec3 torque(0.0F);
            for (int ix = 0; ix < n; ++ix) {
                for (int iy = 0; iy < ny; ++iy) {
                    for (int iz = 0; iz < n; ++iz) {
                        const glm::vec3 local = -half + (glm::vec3(ix, iy, iz) + 0.5F) * cell;
                        const glm::vec3 arm = rot * local;
                        const glm::vec3 p = st->position + arm;
                        const float surface = level + snap.height(glm::vec2(p.x, p.z));
                        const float frac = std::clamp((surface - (p.y - ey)) / (2.0F * ey), 0.0F, 1.0F);
                        if (frac <= 0.0F) continue;
                        // Archimedes: the displaced water's weight, against gravity.
                        glm::vec3 f = -gravity * (density * cell_volume * frac);
                        // Drag of the cell's motion through still water.
                        const glm::vec3 v = st->linear_velocity + glm::cross(st->angular_velocity, arm);
                        f -= v * (std::max(b.drag, 0.0F) * cell_mass * frac);
                        force += f;
                        torque += glm::cross(arm, f);
                    }
                }
            }
            if (force != glm::vec3(0.0F)) world.add_force(rb.body, force, step_dt);
            if (torque != glm::vec3(0.0F)) world.add_torque(rb.body, torque, step_dt);
            // Next tick samples around here: the body moves a little in one tick.
            const glm::vec3 reach = glm::abs(rot[0]) * half.x + glm::abs(rot[1]) * half.y + glm::abs(rot[2]) * half.z;
            const float moved = glm::length(st->linear_velocity) * step_dt;
            regions.push_back({glm::vec2(st->position.x, st->position.z),
                               std::max(reach.x, reach.z) + moved});
        }
        // Prepare the next tick's surface while this tick steps. The rows the
        // choppy displacement can reach: crests move sideways by about the
        // significant wave height times the choppiness.
        const float margin = 1.0F + ref->params().choppiness * water::significant_height(ref->params().spectrum);
        rt.prefetch->request(ref, next_time, cascades, std::move(regions), margin);
    }
    rt.time_s = next_time;
}

} // namespace engine::scene
