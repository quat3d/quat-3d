#pragma once

// FrameRenderer — the `game` executable's per-frame rendering (app layer).
//
// Owns the per-frame-in-flight deferred chains (DeferredFrame: every pass
// instance, the transient image pool and the skinning buffers of one slot),
// the temporal state shared by both slots (TAA history, adapted exposure), the
// sky / environment (atmosphere LUTs, dynamic IBL probe), the command buffers
// and frame synchronisation, and the QUAT_SCREENSHOT capture.
//
// A frame, in order (main thread):
//   ensure_swapchain()     rebuild after a resize, a display / scale change,
//                          an out-of-date present or a lost surface
//                          (frame_swapchain.cpp, #234)
//   wait_for_slot()        the slot's fence — its resources are free again
//   acquire_and_begin()    acquire the swapchain image, begin the command buffer
//   gather()               light, point lights, draw lists, skinning work and
//                          the shadow view from the ticked scene
//   record()               build, compile and execute the render graph
//   submit_and_present()   (screenshot copy,) submit, present, next slot
//
// Not movable: passes and the remote bridge hold pointers into it.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "app/frame_sync.hpp"
#include "app/pick_readback.hpp"
#include "app/surface_health.hpp"
#include "app/swapchain_rebuild.hpp"
#include "app/capture_sequence.hpp"
#include "app/screenshot_capture.hpp" // CaptureSource
#include "app/volumetrics_runtime.hpp"
#include "engine/astro/sky_state.hpp"
#include "engine/renderer/ambient_illuminance.hpp"
#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/bloom_pass.hpp"
#include "engine/renderer/color_lut.hpp"
#include "engine/renderer/dof_pass.hpp"
#include "engine/renderer/cloud_settings.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/dynamic_ibl.hpp"
#include "engine/renderer/exposure_pass.hpp"
#include "engine/renderer/gtao_pass.hpp"
#include "engine/renderer/hdri_environment.hpp"
#include "engine/renderer/hiz_pass.hpp"
#include "engine/renderer/instance_lod.hpp"
#include "engine/renderer/instance_lod_history.hpp"
#include "engine/renderer/light_clusters.hpp"
#include "engine/renderer/light_cull_pass.hpp"
#include "engine/renderer/jitter.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/motion_blur_pass.hpp"
#include "engine/renderer/motion_history.hpp"
#include "engine/renderer/non_finite_counters.hpp"
#include "engine/renderer/ocean_sim_pass.hpp"
#include "engine/renderer/ocean_wake_pass.hpp"
#include "engine/renderer/ocean_surface_pass.hpp"
#include "engine/renderer/gi_auto_spacing.hpp"
#include "engine/renderer/gi_spacing_advice.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/shadow_ao_settings.hpp"
#include "engine/renderer/render_settings.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/renderer/star_field_pass.hpp"
#include "engine/renderer/morph_pass.hpp"
#include "engine/renderer/skinning_pass.hpp"
#include "engine/renderer/ssr_pass.hpp"
#include "engine/renderer/tonemap_pass.hpp"
#include "engine/renderer/debug_line_pass.hpp"
#include "engine/renderer/transparent_pass.hpp"
#include "engine/renderer/cloud_shadow_pass.hpp"
#include "engine/renderer/wind_field_pass.hpp"
#include "engine/renderer/weather_gbuffer_pass.hpp"
#include "engine/renderer/upscaler.hpp"
#include "engine/renderer/velocity.hpp"
#include "engine/renderer/velocity_pass.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/core/frame_profiler.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/gpu_profiler.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/scene/material_override.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/ocean.hpp"
#include "engine/scene/season.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/wind_field.hpp"
#ifdef ENGINE_EDITOR
#include "engine/renderer/imgui_pass.hpp"
#endif

struct ImDrawData;

namespace engine::renderer {
class TerrainPass;
}
namespace engine::rhi {
class Device;
class PipelineCache;
class PresentTarget;
} // namespace engine::rhi
namespace engine::scene {
class Scene;
struct CameraMatrices;
struct FrameDrawStats;
} // namespace engine::scene
namespace quat::app {

class DecalRuntime;
class BiomeRuntime;
class GrassRuntime;
class ParticleRuntime;
class PrecipitationRuntime;

// The scene's HDRI panorama (R21): its project-relative path and whether it
// loaded (`error` says why not).
struct HdriStatus {
    std::string   path;
    bool          loaded = false;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::string   error;
};

inline constexpr std::uint32_t k_frames_in_flight = 2;
// Stage the image-acquire semaphore is waited at; the swapchain image's first
// render-graph barrier is chained to it.
inline constexpr VkPipelineStageFlags2 k_acquire_wait_stage =
    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
// Stage the render-finished semaphore (which present waits on) is signalled
// at. Every transition of the swapchain image into PRESENT_SRC — the graph's
// final barrier and the screenshot round trip — uses it as its second scope,
// so the signal chains onto the transition and present cannot race it
// (issue #9).
inline constexpr VkPipelineStageFlags2 k_present_signal_stage =
    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

// Per-skinned-entity GPU buffers for one frame slot: this and last frame's
// joint matrices (host visible, re-uploaded each frame), the skinned vertex
// output (device local, written by the skinning pass and read by the GBuffer
// as a vertex buffer) and the positions skinned with last frame's palette
// (velocity, R11).
struct SkinnedEntityGpu {
    engine::rhi::GpuBuffer joints;
    engine::rhi::GpuBuffer prev_joints;
    engine::rhi::GpuBuffer skinned_verts;
    engine::rhi::GpuBuffer prev_positions;
    VkDeviceAddress        joints_addr = 0;
    VkDeviceAddress        prev_joints_addr = 0;
    VkDeviceAddress        skinned_addr = 0;
    VkDeviceAddress        prev_positions_addr = 0;
    std::uint32_t          vertex_count = 0;
    std::uint32_t          joint_count = 0;
    std::uint64_t          used_frame = 0; // last frame that drew it (prune_deform_buffers)
};

// Per-morphed-entity GPU buffers for one frame slot (#302): this and last
// frame's weights (host visible, re-uploaded each frame), the morphed vertex
// output (device local, written by the morph pass, read by the skinning pass
// or drawn directly) and the positions morphed with last frame's weights
// (velocity, R11).
struct MorphEntityGpu {
    engine::rhi::GpuBuffer weights;
    engine::rhi::GpuBuffer prev_weights;
    engine::rhi::GpuBuffer morphed_verts;
    engine::rhi::GpuBuffer prev_positions;
    VkDeviceAddress        weights_addr = 0;
    VkDeviceAddress        prev_weights_addr = 0;
    VkDeviceAddress        morphed_addr = 0;
    VkDeviceAddress        prev_positions_addr = 0;
    std::uint32_t          vertex_count = 0;
    std::uint32_t          target_count = 0;
    std::uint64_t          used_frame = 0;
};

// Per-frame-in-flight bundle for the live deferred chain. Each frame slot owns
// its own pass instances (which hold per-frame descriptor buffers) and transient
// image pool, so building frame N+1's graph never stomps resources still in use
// by frame N. The main loop waits on the slot's fence before reusing it, which
// makes resetting the pool and rebuilding the descriptor buffers safe.
struct DeferredFrame {
    engine::renderer::MeshPass       mesh;
    engine::renderer::LightCullPass  light_cull;
    engine::renderer::LightingPass   lighting;
    engine::renderer::TonemapPass    tonemap;
    engine::renderer::DebugLinePass  debug_lines; // overlays over the LDR image (#277)
    engine::renderer::MorphPass      morph;
    engine::renderer::SkinningPass   skinning;
    engine::renderer::ShadowPass     shadow;
    engine::renderer::HiZPass        hiz;
    engine::renderer::GtaoPass       gtao;
    engine::renderer::TransparentPass transparent;
    engine::renderer::BloomPass      bloom;
    engine::renderer::ExposurePass   exposure;
    engine::renderer::WindFieldPass  wind;          // R13.1 global wind field
    engine::renderer::CloudShadowPass cloud_shadow; // R13.1 cloud shadow map
    engine::renderer::WeatherGBufferPass weather_gbuffer; // R14.1 wet ground in the GBuffer
    engine::renderer::OceanSurfacePass ocean;       // R16.1 water surface (invalid: no ocean)
    // R20 cinematic post (optional: they need extended storage formats).
    engine::renderer::DofPass        dof;
    engine::renderer::MotionBlurPass motion_blur;
    // R22.2.1 bright stars (invalid without the catalogue or the atmosphere).
    engine::renderer::StarFieldPass  stars;
    // The look LUT this slot's last frame sampled: kept alive until the slot
    // records again (its fence has then been waited), so swapping the LUT
    // never frees one a frame in flight still reads.
    std::shared_ptr<const engine::renderer::ColorLutTexture> lut_in_use;
#ifdef ENGINE_EDITOR
    engine::renderer::ImGuiPass      imgui;
    // Offscreen scene target for the editor's Viewport panel: the tonemapped
    // frame lands here (instead of the swapchain) and the UI samples it.
    // Recreated when the panel is resized.
    engine::rhi::GpuImage            viewport_image;
    engine::rhi::ImageView           viewport_view;
    VkExtent2D                       viewport_extent{0, 0};
#endif
    engine::rhi::TransientImagePool  pool;
    // Morph and skinning resources, lazily created per deformed entity
    // (keyed by entity), released once an entity stops being drawn.
    std::unordered_map<entt::entity, MorphEntityGpu>   morph_gpu;
    std::unordered_map<entt::entity, SkinnedEntityGpu> skin_gpu;
    std::vector<float>                                 morph_weights_scratch; // frame_deform.cpp
};

// The scene's render inputs for one frame, gathered after the simulation.
// The scene renders at `render_extent` (the upscaler's render scale applied to
// the draw extent) with the projection jittered by `jitter` (R11).
struct FrameScene {
    VkExtent2D                     render_extent{0, 0};
    engine::renderer::ViewJitter   jitter{};
    engine::renderer::ViewMotion   motion{};      // velocity: previous view, jitter
    bool                           reset_history = false; // first frame after reset_temporal()
    glm::mat4 jittered_vp{1.0F};     // jittered view-projection
    glm::mat4 jittered_inv_vp{1.0F};
    engine::renderer::DirectionalLightParams       light;
    // The sun (the HDRI's, world clock's or scene's) as the renderer lights
    // with it; its ambient illuminance drives the dusk exposure
    // compensation (#211).
    engine::renderer::photometry::SunIllumination sun_illumination;
    std::vector<engine::renderer::GpuLight>        point_lights;
    std::vector<engine::renderer::DrawItem>        draws;             // opaque
    std::vector<engine::renderer::DrawItem>        transparent_draws; // back-to-front
    std::vector<engine::renderer::DrawItem>        shadow_draws;
    std::vector<engine::renderer::MorphDispatch>   morph_dispatches; // before `dispatches`
    std::vector<engine::renderer::SkinDispatch>    dispatches;
    // Sun shadows (R12): the camera + sun the cascades are fitted to, and the
    // light-space volume casters are culled against on the CPU.
    engine::renderer::CsmView csm_view{};
    glm::mat4                 shadow_cull_view_proj{1.0F};
    std::uint64_t             frame_number = 0;
    // The weather the frame renders (R13.1): the scene's, or the defaults
    // (wind heading from the grass, when it has some) without one.
    engine::weather::WeatherState weather{};
    bool                          has_weather = false;
    // The season seasonal materials and grass draw with (R25.2).
    std::optional<engine::scene::FrameSeason> season;
    // R22.1: the world clock's sky (none without an enabled clock).
    std::optional<engine::astro::SkyState> sky;
    // R16.1: the scene's enabled ocean (none without one, or with the
    // render settings' ocean group off).
    std::optional<engine::scene::OceanFrame> ocean;
};

// Everything record() draws besides the gathered scene.
struct FrameInputs {
    const FrameScene*                    scene = nullptr;
    const entt::registry*                registry = nullptr; // InstancedMesh placements (R9.2)
    const engine::scene::CameraMatrices* cam = nullptr; // unjittered
    VkExtent2D                           draw_extent{0, 0};
    float                                dt = 0.0F;
    // R20: the lens of the camera `cam` views through when it is not a scene
    // entity (the editor's fly camera); null: the scene's active Camera's.
    const engine::renderer::PhysicalCamera* view_lens = nullptr;
    // Terrain tiles to draw into the GBuffer (null: none this frame).
    engine::renderer::TerrainPass* terrain = nullptr;
    glm::vec3                      terrain_anchor{0.0F};
    float                          terrain_snowline = 0.0F;
    // GPU grass around the camera (null: none); `sim_dt` drives its wind.
    GrassRuntime* grass = nullptr;
    // GPU biome placement around the camera (R14.4; null: none).
    BiomeRuntime* biome = nullptr;
    float         sim_dt = 0.0F;
    // Deferred decals (R24.1; null: none).
    DecalRuntime* decals = nullptr;
    // GPU particles (null: none); simulated on `sim_dt` (frozen while paused).
    ParticleRuntime* particles = nullptr;
    // Rain / snow / lightning and the rain-occlusion map (R13.2; null: none).
    PrecipitationRuntime* precipitation = nullptr;
    // render.pick (#333): a point to pick on this frame (its answer comes
    // from take_pick() once the frame's slot completes).
    std::optional<PickQuery> pick;
    // Debug overlay lines (#277) drawn over the tonemapped image, under the
    // editor UI and inside what screenshots capture; empty: none.
    std::span<const engine::renderer::DebugLine> debug_lines;
#ifdef ENGINE_EDITOR
    // Builds the editor UI (after the scene passes are declared) and returns
    // its draw data, drawn over the swapchain as the last pass.
    std::function<const ImDrawData*()> build_ui;
#endif
};

class FrameRenderer {
public:
    enum class Acquire { ok, retry, failed };
    // ensure_swapchain's outcome: draw, skip the frame (0x0 surface), or stop.
    using SwapchainState = quat::app::SwapchainState;
    // Makes a new window surface after VK_ERROR_SURFACE_LOST_KHR
    // (Device::recreate_surface; the device is the application's).
    using SurfaceRecreateFn = std::function<std::expected<VkSurfaceKHR, engine::core::Error>()>;
    // Points the window's swapchain at the new surface (Swapchain::set_surface).
    using SurfaceAttachFn = std::function<void(VkSurfaceKHR)>;

    FrameRenderer() = default;
    ~FrameRenderer();
    FrameRenderer(const FrameRenderer&) = delete;
    FrameRenderer& operator=(const FrameRenderer&) = delete;
    FrameRenderer(FrameRenderer&&) = delete;
    FrameRenderer& operator=(FrameRenderer&&) = delete;

    // ---- Setup -------------------------------------------------------------
    // The frame slots' passes and the shared temporal state. `with_ui` adds
    // each slot's ImGui pass (editor builds with an active editor). Logs a
    // [fatal] line and returns false on failure. `target` is the window's
    // swapchain or, in headless present mode, the offscreen ring
    // (engine/rhi/present_target.hpp); it outlives the renderer.
    [[nodiscard]] bool create_passes(const engine::rhi::Device& device,
                                     engine::rhi::GpuAllocator& allocator,
                                     engine::rhi::PipelineCache& pipeline_cache,
                                     const engine::rhi::TransferContext& setup_transfer,
                                     const std::string& shader_dir,
                                     engine::rhi::PresentTarget& target, bool with_ui);
    // Every tunable renderer parameter (A8, including the R11 upscaler
    // group). Read by the passes each frame; the editor's Renderer panel, the
    // remote API and scene files edit it.
    [[nodiscard]] engine::renderer::RenderSettings& render_settings() { return settings_; }
    // What the GI's spacing chooser did last frame (#442): the spacing the
    // cache runs with, whether the engine picked it, the free height behind
    // the choice.
    [[nodiscard]] const engine::renderer::GiSpacingStatus& gi_spacing_status() const {
        return gi_auto_.status();
    }
    // Per-entity derived materials of MaterialOverride components (A8): the
    // remote bridge resolves them each frame, gather() draws them.
    [[nodiscard]] engine::scene::MaterialOverrideStore& material_overrides() {
        return material_overrides_;
    }
    // Runtime-generated meshes (R23.2): games, remote tools and scripts
    // submit; the remote bridge resolves DynamicMesh components, record()
    // stages the uploads.
    [[nodiscard]] engine::scene::DynamicMeshStore& dynamic_meshes() { return dynamic_meshes_; }
    // Camera cut (scene load, play enter / exit, active-camera change,
    // teleport): the next frame drops the motion history and previous view
    // (velocity 0) and resolves without the TAA / upscaler history.
    void reset_temporal() {
        temporal_.reset();
        prev_wind_params_.reset(); // a cut: no field motion across it
        gi_reset_ = true;          // R15.1: the probes restart where the camera lands
    }
#ifdef ENGINE_EDITOR
    // Re-uploads the editor's font atlas into every frame slot's UI pass
    // after the editor rebuilt it (display scale change). Waits for the
    // device to idle first; rare, so the stall does not matter.
    void reload_ui_fonts();
#endif
    // Atmosphere LUTs + dynamic IBL probe, lit by the scene's sun. Optional:
    // failures are logged and fall back to the procedural sky / flat ambient.
    void create_environment(engine::scene::Scene& scene,
                            engine::rhi::PipelineCache& pipeline_cache,
                            const std::string& shader_dir);
    // R21: the HDRI environment and screen-space reflections
    // (frame_environment.cpp). Optional: failures are logged and the frame
    // renders without them.
    void create_reflections(engine::rhi::PipelineCache& pipeline_cache,
                            const std::string& shader_dir);
    // R15.1: the radiance cache (probe volume) and its tier-0 voxel tracer
    // (frame_gi.cpp). Optional: failures are logged and the frame renders
    // with the IBL / flat ambient only.
    void create_gi(engine::rhi::PipelineCache& pipeline_cache, const std::string& shader_dir);
    // R22.2.1: loads the bright star catalogue (`catalogue`, cooked
    // assets/sky/bright_stars.qsc) and creates each slot's star pass. A
    // missing or invalid file only warns: the sky renders without stars.
    void create_star_field(engine::rhi::PipelineCache& pipeline_cache,
                           const std::string& shader_dir,
                           const std::filesystem::path& catalogue);
    // Loads `relative` (a project-relative Radiance .hdr confined to
    // `project_root`; empty clears it) as the environment's HDRI, used while
    // render_settings().environment.source is hdri. A failed load keeps the
    // current HDRI; hdri_status().error says why.
    [[nodiscard]] std::expected<void, engine::core::Error>
    set_hdri(const std::string& relative, const std::filesystem::path& project_root);
    [[nodiscard]] const HdriStatus& hdri_status() const { return hdri_status_; }
    // The loaded HDRI's sun analysis; null while no HDRI is loaded. With the
    // render settings it decides who owns the sun (scene::resolve_sun).
    [[nodiscard]] const engine::renderer::HdriSun* hdri_sun() const;
    // Command buffers and frame synchronisation. Fence waits give up after
    // `gpu_timeout_ns` (a GPU hang, issue #110). False on failure (logged).
    [[nodiscard]] bool create_frame_sync(
        std::uint64_t gpu_timeout_ns = FrameFences::k_default_timeout_ns);
    // QUAT_SCREENSHOT: the final frame is written to `path` as binary PPM.
    void set_screenshot_path(std::optional<std::filesystem::path> path) {
        screenshot_path_ = std::move(path);
    }
    // QUAT_SCREENSHOT_SEQUENCE: every frame of the range is written as its own
    // image (capture_sequence.hpp); none: no sequence.
    void set_capture_sequence(std::optional<CaptureSequence> sequence);
    // Frames of the sequence that could not be written (known once its last
    // frame is done): the run must then exit non-zero.
    [[nodiscard]] std::uint64_t capture_failures() const { return capture_failures_; }
    // Bounded captures (AppConfig::settle_exposure): auto exposure seeds from
    // each frame's metering instead of adapting toward it.
    void set_settle_exposure(bool settle) { settle_exposure_ = settle; }
    // AppConfig::tonemap_override: forces the tonemap operator (#367).
    void set_tonemap_override(std::optional<int> op) { tonemap_override_ = op; }
    // Teardown, after the device went idle. Idempotent.
    void destroy_frame_sync();

    // ---- Per frame ---------------------------------------------------------
    void request_swapchain_recreate() { surface_health_.request_swapchain(); }
    // How a lost window surface is replaced (#234); never set in headless
    // present mode, whose offscreen target has no surface to lose.
    void set_window_surface(SurfaceRecreateFn recreate, SurfaceAttachFn attach) {
        recreate_surface_ = std::move(recreate);
        attach_surface_ = std::move(attach);
    }
    // Rebuilds the surface and / or swapchain when due (requested, stale
    // against `pixel_extent`, lost, or paused on a 0x0 surface), after a
    // bounded wait for the frames in flight. `paused` while the surface has
    // no area: skip the frame. `failed` (logged) stops the loop; a GPU fault
    // found while waiting is in gpu_fault().
    [[nodiscard]] SwapchainState ensure_swapchain(VkExtent2D pixel_extent);
    // Waits for the next slot's previous submission; returns the slot index,
    // or the GPU fault that ended the wait (device lost, hang: see
    // gpu_fault()). With NaN/Inf counting on (debug builds, or
    // QUAT_NON_FINITE_CHECK=1), also logs once when that frame's guards
    // replaced non-finite values.
    [[nodiscard]] std::expected<std::uint32_t, GpuFault> wait_for_slot();
    [[nodiscard]] Acquire acquire_and_begin();
    // Accumulates the frame clock: the clouds' drift (with the scene's
    // weather: integrates its wind at cloud height, R13.1) and the material
    // clock (MaterialInput::time), so animated materials follow frame time
    // like everything else instead of the wall clock (deterministic captures,
    // #128).
    void advance_time(float dt);
    // The global wind field's clock (advanced by simulated time in record()):
    // CPU wind queries use it to match what the frame draws.
    [[nodiscard]] const engine::weather::WindAdvection& wind_clock() const { return wind_clock_; }

    [[nodiscard]] VkExtent2D present_extent() const;
    [[nodiscard]] FrameScene gather(engine::scene::Scene& scene,
                                    const engine::scene::CameraMatrices& cam,
                                    VkExtent2D draw_extent, std::uint64_t frame_number);
    // Builds and executes this frame's graph. False on a fatal pass error
    // (logged).
    [[nodiscard]] bool record(const FrameInputs& in);

    // Scene draws record() submitted this frame, counted after batching
    // (opaque + shadow + transparent, InstancedMesh batches included). Valid
    // from inside build_ui on.
    [[nodiscard]] std::size_t draw_count() const { return draw_count_; }
    // The scene's render extent (before upscaling) and the draw extent it is
    // resolved to (the editor viewport image, or the swapchain), in pixels,
    // for the frame record() is building. Valid from inside build_ui on.
    [[nodiscard]] VkExtent2D render_extent() const { return render_extent_; }
    // The window's pixel density (SDL_GetWindowPixelDensity), which the
    // upscaler's `auto` mode resolves against; call before record().
    void set_pixel_density(float density) { pixel_density_ = density; }
    [[nodiscard]] VkExtent2D draw_extent() const { return draw_extent_; }

    [[nodiscard]] VkCommandBuffer command_buffer() const { return command_buffers_[frame_]; }
    [[nodiscard]] std::uint32_t frame_slot() const { return frame_; }
    // The final scene image (no editor UI), for remote screenshots.
    [[nodiscard]] CaptureSource capture_source() const;
    // After `slot`'s fence wait: the answer of the pick its frame recorded.
    [[nodiscard]] std::optional<PickAnswer> take_pick(std::uint32_t slot);
    // `sequence_frame`: this frame's index when it is one of the sequence's
    // (set_capture_sequence); the last one waits for the GPU and finishes the
    // files, the rest never do.
    // `screenshot_frame`: copy this frame to the QUAT_SCREENSHOT file. False
    // on a fatal submit / present error (logged; gpu_fault() says which).
    [[nodiscard]] bool submit_and_present(bool screenshot_frame,
                                          std::optional<std::uint64_t> sequence_frame = std::nullopt);
    // The GPU fault that stopped the frame loop (issue #110): any failed
    // submit, fence wait / reset, acquire or present. Rendering cannot
    // continue once it is set.
    [[nodiscard]] const std::optional<GpuFault>& gpu_fault() const { return fences_.fault(); }

private:
    [[nodiscard]] engine::renderer::CloudSettings current_clouds() const;

    // ---- R11 temporal view and upscale (frame_temporal.cpp) -----------------
    // The upscaler settings in effect: settings_.upscaler, at native scale
    // while settings_.taa is off (upscaling needs the temporal resolve).
    [[nodiscard]] engine::renderer::UpscalerSettings current_upscaler() const;
    // Fills `out`'s render extent, jitter (none while TAA is off), jittered
    // matrices, view motion and camera-cut flag; starts the motion frame.
    void begin_view(FrameScene& out, const engine::scene::CameraMatrices& cam,
                    VkExtent2D draw_extent, std::uint64_t frame_number);
    // Material texture LOD bias for rendering at `render` and showing at `display`.
    void apply_texture_lod_bias(DeferredFrame& frame, VkExtent2D render, VkExtent2D display);
    // Declares the upscale of `hdr` (render extent) to `display`; returns the
    // display-extent HDR image post-processing continues from.
    [[nodiscard]] std::expected<engine::rhi::ResourceHandle, engine::core::Error>
    add_upscale(engine::rhi::RenderGraph& graph, const FrameScene& scene,
                engine::rhi::ResourceHandle hdr, const engine::renderer::GBufferTargets& gbuffer,
                VkExtent2D display, engine::rhi::ResourceHandle reactive = {});
    // ---- R20 cinematic post (frame_post.cpp) ------------------------------------
    // Depth of field and motion blur on the display-extent `hdr` (after the
    // upscaler); returns the image bloom and the tonemap continue from.
    [[nodiscard]] engine::rhi::ResourceHandle
    add_cinematic_post(engine::rhi::RenderGraph& graph, const FrameInputs& in,
                       const engine::renderer::GBufferTargets& gbuffer,
                       engine::rhi::ResourceHandle hdr);
    // The tonemap's look (operator, grading, film, LUT, physical exposure)
    // for this frame; (re)loads the look LUT when grading.lut changed.
    [[nodiscard]] engine::renderer::TonemapLook tonemap_look(const FrameInputs& in,
                                                             DeferredFrame& frame);
    void update_color_lut();
    // ---- R21 environment and reflections (frame_environment.cpp) ----------
    struct EnvironmentMaps {
        engine::renderer::IblViewSet ibl{};
        VkImageView                  background = VK_NULL_HANDLE; // HDRI cube, else none
    };
    // The HDRI is loaded and selected (settings_.environment.source).
    [[nodiscard]] bool hdri_active() const;
    [[nodiscard]] engine::renderer::HdriBakeSettings hdri_bake_settings() const;
    // Declares the HDRI bake (when its inputs changed) or the sky probe's
    // step, before every pass that samples the maps; returns those maps.
    [[nodiscard]] EnvironmentMaps add_environment(engine::rhi::RenderGraph& graph,
                                                  const glm::vec3& sun_to);
    // SsrPass for this frame (invalid handle when off or unavailable).
    [[nodiscard]] engine::rhi::ResourceHandle
    add_reflections(engine::rhi::RenderGraph& graph, const FrameScene& fs,
                    const engine::renderer::GBufferTargets& gbuffer,
                    const engine::renderer::HiZTargets& hiz, const glm::vec3& camera);
    // The colour next frame's reflections read (after the last HDR writer).
    void add_reflection_color(engine::rhi::RenderGraph& graph, engine::rhi::ResourceHandle hdr);
    [[nodiscard]] engine::renderer::LightingTuning
    lighting_tuning(engine::rhi::ResourceHandle reflections, VkImageView background) const;
    // R15.1 (frame_gi.cpp): voxelises the scene when it changed, traces and
    // updates the probe volume around the camera; the view the lighting pass
    // samples (invalid when GI is off or unavailable).
    [[nodiscard]] engine::renderer::RadianceCacheView
    add_gi(engine::rhi::RenderGraph& graph, const FrameInputs& in, const FrameScene& fs,
           const glm::vec3& camera, const engine::renderer::ClusteredLights& lights,
           const engine::renderer::IblViewSet& ibl, const engine::renderer::LightingTuning& tuning);
    // ---- R13.3 / R13.4 volumetrics (frame_volumetrics.cpp) ------------------
    // Aerial perspective, volumetric clouds and froxel fog composited over
    // `hdr` (the lit image at the render extent). Failures are logged and
    // leave the image as it was.
    void add_volumetrics(engine::rhi::RenderGraph& graph, const FrameScene& fs,
                         const engine::scene::CameraMatrices& cam,
                         const engine::renderer::GBufferTargets& gbuffer,
                         engine::rhi::ResourceHandle hdr,
                         const engine::renderer::CascadedShadows& shadows,
                         const engine::renderer::CloudShadowMap& cloud_shadow,
                         const engine::renderer::ClusteredLights& lights,
                         const engine::renderer::IblViewSet& ibl,
                         const engine::renderer::RadianceCacheView& gi,
                         const entt::registry* registry);
    // The media add_volumetrics composited this frame (none without
    // volumetrics), for the passes drawn over the composite (R27.4).
    [[nodiscard]] engine::renderer::FrameMedia frame_media() const;
    // ---- R16.1 ocean (frame_ocean.cpp) --------------------------------------
    // The FFT simulation's compute passes (nothing without an ocean), and the
    // water surface over the composited HDR, writing the GBuffer depth and
    // velocity.
    // Failures are logged and leave the frame without water.
    [[nodiscard]] std::optional<engine::renderer::OceanSimOutput>
    add_ocean_simulation(engine::rhi::RenderGraph& graph, const FrameScene& fs);
    void add_ocean_surface(engine::rhi::RenderGraph& graph, DeferredFrame& fr, const FrameScene& fs,
                           const engine::scene::CameraMatrices& cam,
                           const engine::renderer::OceanSimOutput& sim,
                           const engine::renderer::GBufferTargets& gbuffer, engine::rhi::ResourceHandle hdr,
                           const engine::renderer::IblViewSet& ibl,
                           const engine::renderer::RadianceCacheView& gi);
    // The editor's R12 settings (defaults in headless builds).
    // R22.2.1 night sky (frame_night_sky.cpp): the exposure this frame's
    // HDR is pre-exposed with, the sky-view LUT's extra lights, and the star
    // field over the lit HDR.
    [[nodiscard]] float choose_pre_exposure(const FrameInputs& in, const DeferredFrame& fr) const;
    [[nodiscard]] engine::renderer::SkyLights sky_lights(const FrameScene& scene) const;
    void add_star_field(engine::rhi::RenderGraph& graph, const FrameInputs& in,
                        const engine::renderer::GBufferTargets& gbuffer,
                        engine::rhi::ResourceHandle hdr);

    [[nodiscard]] engine::renderer::CsmSettings current_csm() const;
    [[nodiscard]] engine::renderer::GtaoSettings current_gtao() const;
    [[nodiscard]] engine::renderer::ContactShadowSettings current_contact_shadows() const;
    void recreate_render_finished();
    // After a ready swapchain rebuild (frame_swapchain.cpp): grows the
    // render-finished semaphores and, when the format changed, recreates the
    // passes built for the old one (tonemap, UI) and the viewport targets.
    [[nodiscard]] std::expected<void, std::string> after_swapchain_rebuild();
    friend class FrameSwapchainOps;
    [[nodiscard]] bool record_screenshot_copy(VkCommandBuffer cmd);

    // ---- R4 profiling (frame_profiling.cpp) -------------------------------------
    // Timestamp zones per pass, created with the frame sync; the frame
    // profiler learns whether GPU timing is available.
    void create_gpu_profiler();
    // After the slot's fence: the GPU timings of the frame the slot last
    // recorded go to the frame profiler.
    void collect_gpu_timings();
    // Per-frame counters (QUAT_PLOT): scene draws / instances / triangles
    // and the VMA heaps' usage and budget.
    void plot_frame_counters(const engine::scene::FrameDrawStats& draws);
    void write_screenshot() const;
    // The sequence's copy of frame `frame` into this frame's `cmd`; false when
    // it is not one of the sequence's frames (or could not be recorded).
    // The present image of the frame being recorded, as a capture source.
    [[nodiscard]] ReadbackSource present_capture_source() const;
    [[nodiscard]] bool record_sequence_copy(VkCommandBuffer cmd, std::uint64_t frame);

    const engine::rhi::Device* device_ = nullptr;
    engine::rhi::GpuAllocator* allocator_ = nullptr;
    engine::rhi::PresentTarget* present_target_ = nullptr;
    VkFormat                   ldr_format_ = VK_FORMAT_UNDEFINED;
    bool                       editor_active_ = false;
    engine::renderer::RenderSettings settings_;
    // Destroyed (cleared) with the frame sync, after the device went idle.
    engine::scene::MaterialOverrideStore material_overrides_{k_frames_in_flight};
    engine::scene::DynamicMeshStore dynamic_meshes_{
        engine::scene::DynamicMeshStore::Config{std::size_t{8} << 20, k_frames_in_flight, std::size_t{256} << 20}};

    // Drives the clouds' wind drift (settings_.clouds.time_s is ignored). The
    // frame loop accumulates it always, like the animated sky in other engines
    // — not gated on play mode.
    float cloud_time_s_ = 0.0F;
    double material_time_s_ = 0.0; // double: no precision loss over long sessions
    bool   settle_exposure_ = false; // set_settle_exposure()
    std::optional<int> tonemap_override_; // set_tonemap_override()
    // R13.1: while the scene has weather, the clouds' drift integrated from
    // its wind (km), and the weather / camera of the last gathered frame.
    glm::vec2                     cloud_drift_km_{0.0F};
    engine::weather::WeatherState weather_{};
    bool                          has_weather_ = false;
    glm::vec3                     camera_pos_{0.0F};
    engine::weather::WindAdvection wind_clock_{};
    // The wind field params the last frame drew (grass velocity, R11), and
    // its wind clock time (foliage velocity, R14.2).
    std::optional<engine::weather::WindFieldParams> prev_wind_params_{};
    double                                          prev_wind_time_s_ = 0.0;

    // Temporal state shared by both slots (audit A2 / A11): the upscaler (its
    // history), one adapted luminance and the motion history, each advanced
    // exactly once per frame. Declared before `frames_` so it outlives every
    // pass that references it.
    std::unique_ptr<engine::renderer::Upscaler>      upscaler_;
    bool                                             backend_warned_ = false;
    engine::renderer::VelocityPass                   velocity_;
    engine::renderer::TemporalView                   temporal_;
    std::shared_ptr<engine::renderer::ExposureState> exposure_state_;
    // The cascaded shadow map + GPU fit state, shared by both slots (R12).
    std::shared_ptr<engine::renderer::CsmShared>     csm_shared_;
    // R9.4.2: stable LOD history slots of the instanced placements and the
    // camera cull's history, shared by both slots (the casters' history is
    // in csm_shared_).
    engine::renderer::LodSlots                          lod_slots_;
    std::shared_ptr<engine::renderer::InstanceLodHistory> mesh_lod_history_;
    std::array<DeferredFrame, k_frames_in_flight>    frames_;
    std::array<PickReadback, k_frames_in_flight>     picks_; // render.pick per slot
    std::array<std::optional<std::uint64_t>, k_frames_in_flight> failed_picks_{};

    std::optional<engine::renderer::AtmospherePass> atmosphere_;
    // R13.3 / R13.4: volumetric clouds, aerial perspective and froxel fog
    // (null when creation failed: no clouds, no fog).
    std::unique_ptr<VolumetricsRuntime>             volumetrics_;
    std::shared_ptr<const engine::renderer::StarCatalogueGpu> star_catalogue_;
    // The frame being recorded is pre-exposed with this (choose_pre_exposure).
    float pre_exposure_ = 1.0F;
    float previous_pre_exposure_ = 1.0F; // the last frame's pre_exposure_
    std::optional<engine::renderer::DynamicIbl>     dynamic_ibl_;
    // R21: the HDRI panorama's maps and the screen-space reflections (shared
    // by both slots; each owns its own cross-frame state).
    std::optional<engine::renderer::HdriEnvironment> hdri_;
    std::optional<engine::renderer::SsrPass>         ssr_;
    // R15.1: the radiance cache and its tier-0 tracer, shared by both slots
    // (each keeps per-slot constants and descriptors). Null when creation
    // failed.
    std::optional<engine::renderer::ProbeVolume>     gi_probes_;
    std::unique_ptr<engine::renderer::VoxelTracer>   gi_tracer_;
    bool                                             gi_reset_ = false; // camera cut
    engine::renderer::GiSpacingMonitor               gi_spacing_; // warns once about coarse probes (#442)
    float                                            gi_budget_warned_m_ = 0.0F; // spacing already warned about
    engine::renderer::GiAutoSpacing                  gi_auto_;    // picks the spacing from the free height (#442)
    bool                                             gi_boxes_warned_ = false; // lit boxes past the cap (#598)
    // R16.1: the FFT ocean's simulation (shared by both slots: its foam
    // carries over between frames) and the wave time it last ran at.
    std::optional<engine::renderer::OceanSimPass>    ocean_sim_;
    std::optional<double>                            ocean_time_s_;
    float                                            ocean_dt_ = 0.0F; // wave time since last frame
    std::optional<engine::renderer::OceanWakePass>   ocean_wake_;  // hull foam (R16.3)
    bool ocean_wake_failed_ = false; // its creation failed (warned once; not retried)
    HdriStatus                                       hdri_status_;
    bool hdri_was_active_ = false; // last frame lit by the HDRI (SSR history reset on change)
    // Debug NaN/Inf counters of the bloom / TAA guards (issue #45); empty
    // unless enabled (see wait_for_slot).
    std::optional<engine::renderer::NonFiniteCounters> non_finite_;

    // image_available + in-flight fence are per frame-in-flight; render_finished
    // is per swapchain image (it is signalled by the submit that targets that
    // image and waited on by its present).
    VkCommandPool                                   command_pool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, k_frames_in_flight> command_buffers_{};
    std::array<VkSemaphore, k_frames_in_flight>     image_available_{};
    FrameFences                                     fences_; // in-flight fence per slot
    std::vector<VkSemaphore>                        render_finished_;
    SurfaceHealth                                   surface_health_;
    SurfaceRecreateFn                               recreate_surface_;
    SurfaceAttachFn                                 attach_surface_;
    // What the format-dependent passes (tonemap, UI) are recreated with when
    // a swapchain rebuild changes format (frame_swapchain.cpp).
    engine::rhi::PipelineCache* pipeline_cache_ = nullptr;
    std::string                 shader_dir_;
    VkFormat                    built_format_ = VK_FORMAT_UNDEFINED;

    std::uint32_t frame_ = 0;       // current frame-in-flight slot
    std::uint32_t image_index_ = 0; // acquired swapchain image
    VkExtent2D    draw_extent_{0, 0};
    VkExtent2D    render_extent_{0, 0}; // draw_extent_ x the upscaler's render scale
    float         pixel_density_ = 1.0F; // the window's (resolves upscaler `auto`)
    std::size_t   draw_count_ = 0;

    // R20 look LUT: the settings path it was loaded for (also after a failed
    // load, which is logged once) and the texture.
    std::string                                              lut_path_;
    std::shared_ptr<const engine::renderer::ColorLutTexture> lut_;

    std::optional<std::filesystem::path> screenshot_path_;
    std::unique_ptr<CaptureSequenceWriter> sequence_; // QUAT_SCREENSHOT_SEQUENCE
    std::uint64_t capture_failures_ = 0;
    engine::rhi::GpuBuffer     screenshot_buffer_;

    // R4: GPU pass timing and the scratch its results / counters reuse.
    engine::rhi::GpuProfiler                  gpu_profiler_;
    std::vector<engine::core::GpuZoneTiming>  gpu_timings_;
    std::vector<engine::rhi::GpuHeapStats>    heap_stats_;
};

} // namespace quat::app
