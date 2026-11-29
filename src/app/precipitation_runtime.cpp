// PrecipitationRuntime: per-frame precipitation and the rain-occlusion map
// (R13.2). Lightning and thunder are in precipitation_lightning.cpp.

#include "app/precipitation_runtime.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/renderer/terrain_pass.hpp"
#include "engine/scene/instanced_mesh.hpp"
#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/scene.hpp"
#include "engine/weather/precipitation.hpp"
#include "engine/weather/rain_occlusion.hpp"
#include "engine/weather/weather_transition.hpp"
#include "engine/weather/wind_field.hpp"

namespace quat::app {

namespace r = engine::renderer;
namespace w = engine::weather;

namespace {

constexpr double kClockWrapS = 3600.0; // ripples / flutter / splash phases

// The view's PrecipitationView (the active camera's), or the defaults.
[[nodiscard]] engine::scene::PrecipitationView view_settings(const entt::registry& registry) {
    const entt::entity cam = engine::scene::find_active_camera(registry);
    if (cam != entt::null) {
        if (const auto* v = registry.try_get<engine::scene::PrecipitationView>(cam)) return *v;
    }
    return {};
}

} // namespace

PrecipitationRuntime::PrecipitationRuntime(const engine::rhi::Device& device,
                                           engine::rhi::GpuAllocator& allocator,
                                           engine::rhi::PipelineCache& cache, std::string shader_dir,
                                           std::uint32_t frames_in_flight)
    : device_(device), allocator_(allocator), cache_(cache), shader_dir_(std::move(shader_dir)),
      frames_in_flight_(frames_in_flight) {
    // QUAT_STRIKE=<frame>[:<seed>]: a strike in view on that frame (renders
    // that must catch a flash, e.g. CI's storm-lightning row).
    if (const char* env = std::getenv("QUAT_STRIKE"); env != nullptr && *env != '\0') {
        char* end = nullptr;
        const unsigned long long frame = std::strtoull(env, &end, 10);
        if (end != env) {
            forced_frame_ = frame;
            if (*end == ':') {
                const unsigned long seed = std::strtoul(end + 1, nullptr, 10);
                forced_seed_ = static_cast<std::uint32_t>(seed);
            }
        } else {
            std::fprintf(stderr, "[warn] QUAT_STRIKE: expected <frame>[:<seed>], got '%s'\n", env);
        }
    }
}

bool PrecipitationRuntime::ensure_passes() {
    if (pass_ && occlusion_) return true;
    if (create_failed_) return false;
    auto pass = r::PrecipitationPass::create(device_, allocator_, cache_, shader_dir_, frames_in_flight_);
    auto occlusion = r::RainOcclusionPass::create(device_, allocator_, cache_, shader_dir_, frames_in_flight_);
    if (!pass || !occlusion) {
        std::fprintf(stderr, "[warn] precipitation disabled: %s\n",
                     (!pass ? pass.error() : occlusion.error()).message.c_str());
        create_failed_ = true;
        return false;
    }
    pass_ = std::move(*pass);
    occlusion_ = std::move(*occlusion);
    return true;
}

void PrecipitationRuntime::collect_requests(entt::registry& registry) {
    auto view = registry.view<engine::scene::LightningRequest>();
    for (const entt::entity e : view) requests_.push_back(view.get<engine::scene::LightningRequest>(e));
    registry.clear<engine::scene::LightningRequest>();
}

r::PrecipitationLighting PrecipitationRuntime::prepare(engine::rhi::RenderGraph& graph,
                                                       const PrecipitationPrepareInputs& in) {
    active_ = false;
    ++frame_count_;
    // The previous frame's camera, only when that frame drew precipitation:
    // every early return below forgets it, so a re-enable never measures the
    // camera's motion across the gap (streak_camera_velocity).
    const std::optional<glm::vec3> previous_camera = std::exchange(last_camera_, std::nullopt);
    r::PrecipitationLighting lighting{};
    sim_time_s_ += std::max(in.sim_dt, 0.0F);
    if (in.weather == nullptr || in.registry == nullptr || in.cam == nullptr ||
        !in.settings.enabled) {
        strikes_.clear();
        requests_.clear(); // a strike asked for while disabled does not fire on re-enable
        return lighting;
    }
    const engine::scene::PrecipitationView view = view_settings(*in.registry);
    if (!view.enabled) {
        requests_.clear();
        return lighting;
    }
    const w::WeatherState weather = w::sanitized(*in.weather);
    const float intensity = std::clamp(
        weather.precipitation * in.settings.intensity * std::clamp(view.intensity, 0.0F, 2.0F), 0.0F, 1.0F);
    advance_lightning(in, in.settings.lightning);
    play_thunder();
    const bool lightning_on = !strikes_.empty();
    if (intensity <= 0.0F && weather.wetness <= 0.0F && weather.snow <= 0.0F && !lightning_on) {
        return lighting;
    }
    if (!ensure_passes()) return lighting;

    const glm::vec3 camera = in.cam->position;
    const glm::mat4 inv_view = glm::inverse(in.cam->view);
    const glm::vec3 forward = -glm::vec3(inv_view[2]);
    // The mean wind (reference height) and the direction rain falls along.
    const float heading = glm::radians(weather.wind_dir_deg);
    const glm::vec3 wind_mean(std::cos(heading) * weather.wind_speed, 0.0F,
                              std::sin(heading) * weather.wind_speed);
    const float share = w::frame_snow_share(*in.registry);
    const float melt = w::sleet_mixing(weather.temperature_c);
    const float fall_speed = w::mean_fall_speed(std::max(intensity, 0.2F), share, melt);
    const glm::vec2 drift = glm::vec2(wind_mean.x, wind_mean.z) * w::wind_profile(4.0F);
    const w::RainOcclusionFrame occ = w::rain_occlusion_frame(camera, w::precipitation_fall_direction(drift, fall_speed));

    // The map: the frame's shadow casters and the visible InstancedMesh
    // placements culled against its volume, and the terrain.
    const glm::mat4 occ_vp = occ.view_proj();
    r::InstancedDrawList casters = r::batch_draws(in.casters);
    (void)engine::scene::append_instanced_draws(*in.registry, occ_vp, engine::scene::InstancedPass::shadow,
                                                casters);
    std::vector<r::ShadowCaster> extra;
    if (in.terrain != nullptr) {
        // The terrain draws its sun-shadow selection (camera LOD, culled
        // against the cascades' caster volume, which holds the on-screen
        // part of the map; terrain off screen is not in it).
        if (auto fn = in.terrain->shadow_casters(occ_vp, camera, in.terrain_anchor)) {
            extra.push_back(std::move(fn));
        }
    }
    if (auto m = occlusion_->add_to_graph(graph, in.slot, occ, casters, extra)) {
        map_ = *m;
    } else {
        std::fprintf(stderr, "[warn] rain occlusion map: %s\n", m.error().message.c_str());
        map_ = {};
    }

    // This frame's precipitation.
    r::PrecipitationFrame& f = frame_;
    f = r::PrecipitationFrame{};
    f.view = in.cam->view;
    f.proj = in.jittered_proj;
    f.camera = camera;
    f.camera_forward = forward;
    f.camera_velocity = w::streak_camera_velocity(previous_camera ? &*previous_camera : nullptr, camera, in.dt);
    last_camera_ = camera;
    f.extent = in.extent;
    f.sun = in.sun;
    f.sun_transmission = 1.0F - 0.85F * weather.cloud_cover;
    f.dt = std::max(in.sim_dt, 0.0F);
    f.time_s = std::fmod(sim_time_s_, kClockWrapS);
    f.intensity = intensity;
    f.snow_share = share;
    f.temperature_c = weather.temperature_c;
    f.turbulence = weather.turbulence;
    f.wind_mean = wind_mean;
    f.wind = in.wind;
    f.occlusion = occ;
    f.splash_density = in.settings.splashes * std::clamp(view.splashes, 0.0F, 2.0F);
    f.far_layer = in.settings.far_layer;
    f.streak_exposure_s = std::clamp(in.settings.streak_ms, 5.0F, 100.0F) * 1e-3F;
    f.pre_exposure = in.pre_exposure;
    // The brightest strike this frame draws its bolt and lights the scene.
    float flash = 0.0F;
    const ActiveStrike* brightest = nullptr;
    for (const ActiveStrike& s : strikes_) {
        const float v = w::lightning_flash(s.strike, sim_time_s_ - s.strike.time_s);
        if (v > flash) {
            flash = v;
            brightest = &s;
        }
    }
    if (brightest != nullptr) {
        f.bolt = brightest->bolt;
        f.bolt_flash = flash;
        // The deck glows over the channel: light from its cloud end, dimmed
        // with distance (the flash's light spreads under the cloud base).
        const glm::vec3 to = brightest->strike.cloud - camera;
        lighting.flash_direction = glm::normalize(to);
        const float range = std::clamp(1.0F - brightest->strike.distance_m / (1.5F * w::k_lightning_max_distance_m),
                                       0.25F, 1.0F);
        lighting.flash = flash * range;
    }
    active_ = true;
    slot_ = in.slot;

    lighting.occlusion = map_.depth;
    lighting.frame = occ;
    lighting.ripples = in.settings.ripples ? intensity * (1.0F - share) : 0.0F;
    lighting.time_s = static_cast<float>(f.time_s);
    return lighting;
}

engine::rhi::ResourceHandle PrecipitationRuntime::draw(engine::rhi::RenderGraph& graph,
                                                       const PrecipitationDrawInputs& in) {
    if (!active_ || !pass_) return {};
    r::PrecipitationTargets t;
    t.depth = in.depth;
    t.hdr = in.hdr;
    t.occlusion = map_.depth;
    t.lights = in.lights;
    t.ibl = in.ibl;
    active_ = false;
    auto out = pass_->add_to_graph(graph, slot_, frame_, t);
    if (!out) {
        std::fprintf(stderr, "[warn] precipitation: %s\n", out.error().message.c_str());
        return {};
    }
    return out->reactive;
}

} // namespace quat::app
