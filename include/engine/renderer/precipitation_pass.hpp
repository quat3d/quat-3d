#pragma once

// PrecipitationPass — falling rain, snow and sleet around the camera, their
// splashes, distant sheets and haze, and lightning bolts (ROADMAP R13.2).
//
// Simulation (compute, precipitation_sim.slang): a persistent buffer of
// weather::k_precipitation_capacity particles in two nested layers around
// the camera (weather::k_near_layer, k_mid_layer: precipitation.hpp). Each
// layer is a fixed population in a box that follows the camera and wraps
// (constant density by construction), stepped on the simulation clock with
// the global wind field (R13.1) and respawned at the top of its box where
// the rain-occlusion map (RainOcclusionPass) puts it under cover. The
// active share of each layer follows the intensity. Like R10.3's emitters,
// every random property derives from a hash of (layer seed, index,
// generation), so a run is reproducible; unlike them there is no spawn /
// death bookkeeping — a precipitation volume never empties or overflows.
//
// Drawing (one graphics pass over the lit HDR, depth-tested read-only
// against the GBuffer depth, premultiplied-alpha blending,
// precipitation_draw.slang), in order:
//   far layer    a full-screen pass: precipitation haze by distance (Koschmieder
//                visibility, extinction 3.912 / V from the intensity) and,
//                beyond the particle boxes, screen-space rain / snow sheets
//                on camera-centred cylinders (Wang & Wade 2004's double cone
//                and Tatarchuk 2006's composite rain layers), so a storm
//                reads at distance without millions of particles;
//   lightning    the bolt's segments as camera-facing glowing ribbons
//                (emissive, additive), behind the haze;
//   particles    rain drops as velocity-stretched streaks (the camera's
//                exposure blurs a drop into a streak whose brightness its
//                time in a pixel sets: Garg & Nayar, "Photorealistic
//                rendering of rain streaks", SIGGRAPH 2006), widened to at
//                least a pixel with the coverage moved into alpha (Persson,
//                "Phone-wire AA", 2011); snow flakes as tumbling, slightly
//                motion-stretched discs. Both are lit by the sun, the sky
//                (the IBL irradiance cube) and the clustered point / spot
//                lights (R10.1), drops refracting the environment and
//                glinting, flakes scattering;
//   splashes     stateless crowns of droplets (rain) and snow puffs at the
//                rain-occlusion map's first surface (rain_occlusion.hpp).
//
// The draw pass also writes a reactive mask (precipitation_reactive_format,
// blended MAX): precipitation lands somewhere new every frame, so the TAA
// resolve keeps less history there (as FSR 2's reactive mask does) instead
// of averaging thin streaks away. Deliberately, precipitation writes no
// motion vectors: like other alpha-blended effects (FSR 2's guidance, UE's
// translucency) a blended drop has no single surface to reproject, and the
// velocity buffer keeps the opaque scene's motion behind it; the reactive
// mask is what tells the resolve to trust the current frame there.
//
// Per-frame state (constants, descriptors, the bolt's segments) lives in
// frame-in-flight slots: the caller passes the slot and must have waited for
// its previous frame. The particle buffer persists (imported with the
// previous frame's compute write as its availability).
//
// Frame-time budget (1080p, a GTX 1060-class GPU, full intensity): the
// simulation is ~57k threads of a few dozen flops (< 0.05 ms); the
// rain-occlusion map ~0.1-0.2 ms (a depth pass of the nearby casters, 512²);
// the particles ~0.3 ms (57k quads, streaks a few pixels wide); splashes
// 4096 small quads (< 0.05 ms); the far layer one full-screen pass with five
// cylinder layers (~0.15 ms). Target: under 0.8 ms in total. These are
// estimates: measured GPU timings on real hardware are still open (CI runs
// on lavapipe), as is moving the per-particle lighting (now evaluated per
// vertex) into the simulation (ROADMAP R13.2.1).

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/radiance_cache.hpp"
#include "engine/renderer/wind_field_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/weather/lightning.hpp"
#include "engine/weather/precipitation.hpp"
#include "engine/weather/rain_occlusion.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
} // namespace engine::rhi

namespace engine::renderer {

// Mirrors PrecipFrame in lib/precipitation_common.slang (std140, 704 bytes).
struct PrecipitationFrameGpu {
    glm::vec4  view_proj[4]{};
    glm::vec4  inv_view_proj[4]{};
    glm::vec4  view[4]{};
    glm::vec4  inv_proj[4]{};
    glm::vec4  camera{0.0F};
    glm::vec4  camera_velocity{0.0F};
    glm::vec4  sun_direction{0.0F};
    glm::vec4  sun_color{0.0F};
    glm::vec4  screen{0.0F};
    glm::vec4  layer_centre[2]{};
    glm::vec4  layer_half[2]{};
    glm::uvec4 layer_range{0};
    glm::vec4  micro{0.0F};
    glm::vec4  motion{0.0F};
    glm::vec4  wind_rect{0.0F};
    glm::vec4  wind_mean{0.0F};
    glm::vec4  occ_view_proj[4]{};
    glm::vec4  occ_origin{0.0F};
    glm::vec4  occ_u{0.0F};
    glm::vec4  occ_v{0.0F};
    glm::vec4  occ_fall{0.0F};
    glm::ivec4 splash_cell{0};
    glm::vec4  splash{0.0F};
    glm::vec4  look{0.0F};
    glm::vec4  far{0.0F};
    glm::vec4  ambient{0.0F};
    glm::uvec4 seeds{0};
};
static_assert(sizeof(PrecipitationFrameGpu) == 704, "must match precipitation_common.slang PrecipFrame");

// Mirrors precipitation_sim.slang PushConstants (16 bytes).
struct PrecipitationSimPush {
    std::uint32_t layer = 0;
    std::uint32_t base = 0;
    std::uint32_t count = 0;
    std::uint32_t pad = 0;
};

// One bolt segment on the GPU (std430, 32 bytes): a.xyz, width; b.xyz,
// brightness.
struct BoltSegmentGpu {
    glm::vec4 a{0.0F};
    glm::vec4 b{0.0F};
};

inline constexpr std::uint32_t k_precipitation_layer_seeds[2] = {0x52A1C3E5U, 0x1F0B9D27U};
inline constexpr std::uint32_t k_splash_seed = 0x6C8E9CF5U;

// What one frame of precipitation looks like (the app layer fills it from
// the weather, the settings and the camera).
struct PrecipitationFrame {
    // Camera.
    glm::mat4  view{1.0F};
    glm::mat4  proj{1.0F};      // the frame's (jittered) projection
    glm::vec3  camera{0.0F};
    glm::vec3  camera_forward{0.0F, 0.0F, -1.0F};
    glm::vec3  camera_velocity{0.0F}; // m/s (streaks are relative to the camera)
    VkExtent2D extent{0, 0};
    // Light.
    DirectionalLightParams sun{};
    float                  sun_transmission = 1.0F; // through the cloud deck
    // Clock: dt 0 = paused (draws only), time wrapped by the caller.
    float dt = 0.0F;
    double time_s = 0.0;
    // Weather.
    float     intensity = 0.0F;  // weather precipitation x settings
    float     snow_share = 0.0F; // weather::snow_share (transitions blended)
    float     temperature_c = 10.0F;
    float     turbulence = 0.0F;
    glm::vec3 wind_mean{0.0F};  // m/s at the reference height (world)
    WindFieldOutput wind{};     // the global wind field (invalid: wind_mean)
    weather::RainOcclusionFrame occlusion{};
    // Look (render settings x per-camera).
    float splash_density = 1.0F; // 0 = no splashes
    bool  far_layer = true;
    float streak_exposure_s = 1.0F / 30.0F;
    bool  reset = false; // refill the volume (first frame, a teleport)
    // Lightning: this frame's bolt and its brightness (0 = none).
    std::span<const weather::BoltSegment> bolt{};
    float bolt_flash = 0.0F;
    // R22.2.1: the HDR target's pre-exposure; every radiance the pass writes
    // is multiplied by it (photometry.hpp).
    float pre_exposure = 1.0F;
};

// The constants `frame` packs into (exposed for tests).
[[nodiscard]] PrecipitationFrameGpu pack_precipitation_frame(const PrecipitationFrame& frame,
                                                             std::uint32_t frame_index);

// The step parameters of layer `layer` that pack_precipitation_frame hands
// the GPU, as the CPU reference takes them (tests).
[[nodiscard]] weather::PrecipitationStepParams precipitation_step_params(
    const PrecipitationFrame& frame, std::uint32_t layer);

// Haze extinction (1/m) of precipitation at an intensity / mix: Koschmieder,
// sigma = 3.912 / V, with the visibility V falling from 20 km (light rain)
// to 1 km in a downpour and to ~500 m in heavy snow (#669: 250 m laid a milky
// veil over the frame).
[[nodiscard]] float precipitation_extinction(float intensity, float snow_share);

// Scene inputs of the draw pass.
struct PrecipitationTargets {
    rhi::ResourceHandle depth{};     // GBuffer depth (read-only attachment + sampled)
    rhi::ResourceHandle hdr{};       // lit HDR (blended into)
    rhi::ResourceHandle occlusion{}; // RainOcclusionPass map (invalid: nothing is covered)
    ClusteredLights     lights{};
    IblViewSet          ibl{};       // sky irradiance (invalid: black fallback)
    // R15.2: drops, flakes and splashes take the radiance cache's indirect
    // light where it covers them (invalid: the sky's).
    RadianceCacheView   gi{};
};

// R8 UNORM: the draw pass's reactive mask for TAA (UpscalerInputs::reactive).
inline constexpr VkFormat precipitation_reactive_format = VK_FORMAT_R8_UNORM;

struct PrecipitationOutput {
    rhi::ResourceHandle particles{}; // weather::PrecipitationParticle[capacity]
    // How much each pixel's TAA history is unreliable (render extent; invalid
    // when nothing was drawn): feed it to the upscaler as its reactive mask.
    rhi::ResourceHandle reactive{};
};

class PrecipitationPass {
public:
    [[nodiscard]] static std::expected<PrecipitationPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
           const std::string& cooked_shader_dir, std::uint32_t frames_in_flight);

    PrecipitationPass();
    ~PrecipitationPass();
    PrecipitationPass(PrecipitationPass&&) noexcept;
    PrecipitationPass& operator=(PrecipitationPass&&) noexcept;
    PrecipitationPass(const PrecipitationPass&) = delete;
    PrecipitationPass& operator=(const PrecipitationPass&) = delete;

    // Declares the simulation (skipped while dt is 0, except on reset) and,
    // when `targets.hdr` is valid, the draw pass. The first call refills the
    // volume whatever `frame.reset` says.
    [[nodiscard]] std::expected<PrecipitationOutput, core::Error>
    add_to_graph(rhi::RenderGraph& graph, std::uint32_t slot, const PrecipitationFrame& frame,
                 const PrecipitationTargets& targets);

    struct State; // precipitation_internal.hpp

private:
    std::unique_ptr<State> state_;
};

} // namespace engine::renderer
