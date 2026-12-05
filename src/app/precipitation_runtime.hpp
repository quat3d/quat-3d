#pragma once

// Precipitation wiring for the `game` executable (app layer, ROADMAP R13.2):
// turns the scene's weather, the render settings' "precipitation" group and
// the view's PrecipitationView into each frame's rain-occlusion map,
// precipitation draw and lightning, and plays the thunder. Engine-side logic
// (microphysics, the volume, the occlusion frame, the strike schedule, bolts)
// is in engine_weather and unit-tested; this file only schedules it.
//
// Per frame (FrameRenderer::record):
//   prepare()  before the lighting pass: advances the precipitation clock and
//              the lightning, renders the rain-occlusion map when anything is
//              wet, snowy or falling, and returns what the lighting pass
//              needs (cover, ripples, the flash);
//   draw()     after the GPU particles: simulates and draws the precipitation.
// Passes are created on first use: a scene without weather pays nothing.
//
// Lightning: strikes come from the weather's `lightning` amount on the
// simulation clock (weather::strikes_between), from weather.strike requests
// (the weather.strike queue, remote / Lua; take_lightning_requests) and, for renders that must
// catch a flash, from QUAT_STRIKE=<frame>[:<seed>] (a strike in front of the
// camera whose first return stroke lands on that frame). Each strike's
// thunder plays after distance / 343 m/s.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/precipitation_pass.hpp"
#include "engine/renderer/precipitation_settings.hpp"
#include "engine/renderer/rain_occlusion_pass.hpp"
#include "engine/renderer/wind_field_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/audio/audio_types.hpp"
#include "engine/scene/precipitation_view.hpp"
#include "engine/weather/lightning.hpp"
#include "engine/weather/weather_state.hpp"

namespace engine::audio {
class AudioEngine;
}
namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
} // namespace engine::rhi
namespace engine::renderer {
class TerrainPass;
}
namespace engine::scene {
struct CameraMatrices;
}

namespace quat::app {

struct PrecipitationPrepareInputs {
    std::uint32_t                               slot = 0;
    const entt::registry*                       registry = nullptr;
    const engine::scene::CameraMatrices*        cam = nullptr; // unjittered
    glm::mat4                                   jittered_proj{1.0F};
    VkExtent2D                                  extent{0, 0};
    const engine::weather::WeatherState*        weather = nullptr; // null: no weather
    engine::renderer::PrecipitationSettings     settings{};
    float                                       cloud_bottom_km = 1.5F;
    engine::renderer::DirectionalLightParams    sun{};
    engine::renderer::WindFieldOutput           wind{};
    std::span<const engine::renderer::DrawItem> casters{}; // the frame's shadow casters
    engine::renderer::TerrainPass*              terrain = nullptr;
    glm::vec3                                   terrain_anchor{0.0F};
    float                                       sim_dt = 0.0F;
    float                                       dt = 0.0F;
    float                                       pre_exposure = 1.0F; // R22.2.1
};

struct PrecipitationDrawInputs {
    engine::rhi::ResourceHandle        depth{};
    engine::rhi::ResourceHandle        hdr{};
    engine::renderer::ClusteredLights  lights{};
    engine::renderer::IblViewSet       ibl{};
    engine::renderer::RadianceCacheView gi{}; // R15.2: the radiance cache (invalid: none)
};

class PrecipitationRuntime {
public:
    PrecipitationRuntime(const engine::rhi::Device& device, engine::rhi::GpuAllocator& allocator,
                         engine::rhi::PipelineCache& cache, std::string shader_dir,
                         std::uint32_t frames_in_flight);

    // Moves the scene's LightingRequest components (weather.strike) into the
    // runtime; call once per frame with the live registry.
    void collect_requests(entt::registry& registry);

    // Thunder plays through `audio` (null: silent); the clip is loaded once.
    void set_audio(engine::audio::AudioEngine* audio) { audio_ = audio; }

    [[nodiscard]] engine::renderer::PrecipitationLighting
    prepare(engine::rhi::RenderGraph& graph, const PrecipitationPrepareInputs& in);

    // The frame prepare() filled (null while nothing falls): the GI
    // classification keeps the probes around its volume on (#598).
    [[nodiscard]] const engine::renderer::PrecipitationFrame* frame() const {
        return active_ ? &frame_ : nullptr;
    }

    // Returns the reactive mask for the upscaler (invalid: none this frame).
    [[nodiscard]] engine::rhi::ResourceHandle draw(engine::rhi::RenderGraph& graph,
                                                   const PrecipitationDrawInputs& in);

    // The strikes the runtime has seen (tests, debug).
    [[nodiscard]] std::size_t strike_count() const { return strike_count_; }

private:
    struct ActiveStrike {
        engine::weather::LightningStrike         strike;
        std::vector<engine::weather::BoltSegment> bolt;
    };
    struct Thunder {
        double    due_s = 0.0;
        float     gain = 0.0F;
        float     pitch = 1.0F;
    };

    [[nodiscard]] bool ensure_passes();
    void advance_lightning(const PrecipitationPrepareInputs& in, bool enabled);
    void add_strike(const engine::weather::LightningStrike& strike);
    void play_thunder();

    const engine::rhi::Device&  device_;
    engine::rhi::GpuAllocator&  allocator_;
    engine::rhi::PipelineCache& cache_;
    std::string                 shader_dir_;
    std::uint32_t               frames_in_flight_;

    std::optional<engine::renderer::PrecipitationPass> pass_;
    std::optional<engine::renderer::RainOcclusionPass> occlusion_;
    bool                                               create_failed_ = false;

    // This frame, between prepare() and draw().
    bool                                  active_ = false;
    std::uint32_t                         slot_ = 0;
    engine::renderer::PrecipitationFrame  frame_{};
    engine::renderer::RainOcclusionMap    map_{};

    double                    sim_time_s_ = 0.0;
    std::optional<glm::vec3>  last_camera_{};
    std::uint64_t             frame_count_ = 0;
    std::vector<ActiveStrike> strikes_;
    std::vector<engine::scene::LightningRequest> requests_;
    std::vector<Thunder>      thunder_;
    std::size_t               strike_count_ = 0;
    std::uint32_t             request_counter_ = 0;
    // QUAT_STRIKE: the frame a strike is forced on, and its seed.
    std::optional<std::uint64_t> forced_frame_{};
    std::uint32_t                forced_seed_ = 1;

    engine::audio::AudioEngine* audio_ = nullptr;
    bool                        thunder_loaded_ = false;
    bool                        thunder_failed_ = false;
    // A few voices, so a thunder clap does not cut the previous one short.
    std::array<engine::audio::SoundHandle, 3> thunder_voices_{
        engine::audio::invalid_sound, engine::audio::invalid_sound, engine::audio::invalid_sound};
    std::size_t                               next_voice_ = 0;
};

} // namespace quat::app
