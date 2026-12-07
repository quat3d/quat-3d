#include "app/application.hpp"

#include "engine/game/module_set.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include "app/asset_identity.hpp"
#include "app/asset_root.hpp"
#include "app/crash_reports.hpp"
#include "app/demo_scenes.hpp"
#include "app/device_loss.hpp"
#include "app/follow_rigs.hpp"
#include "app/net_status.hpp"
#include "app/present_mode.hpp"
#include "app/window_display.hpp"
#include "app/window_icon.hpp"
#include "engine/core/async_lockstep.hpp"
#include "engine/core/event_ring.hpp"
#include "engine/core/log.hpp"
#include "engine/core/profile.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/scene/bounds.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/precipitation_view.hpp"
#include "engine/scene/weather_api.hpp"
#include "engine/scene/scene_changes.hpp"
#include "engine/scene/scene_io.hpp"
#include "engine/scene/view_clip.hpp"

namespace quat::app {
namespace {

#ifndef NDEBUG
constexpr bool k_enable_validation = true;
#else
constexpr bool k_enable_validation = false;
#endif

VkExtent2D window_pixel_extent(SDL_Window* window) {
    int w = 0;
    int h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    return VkExtent2D{static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)};
}

// The user's input rebinding file (G5): QUAT_INPUT_USER_FILE (empty: none),
// else input.json in SDL's per-user preferences directory.
std::optional<std::filesystem::path> user_input_file() {
    if (const char* env = std::getenv("QUAT_INPUT_USER_FILE"); env != nullptr) {
        if (*env == '\0') return std::nullopt;
        return engine::core::path_from_utf8(env);
    }
    char* pref = SDL_GetPrefPath("quat-3d", "game");
    if (pref == nullptr) return std::nullopt;
    std::filesystem::path out = engine::core::path_from_utf8(pref) / "input.json";
    SDL_free(pref);
    return out;
}

#ifdef ENGINE_EDITOR
// The editor as route_look_event's UI side.
class EditorLookUi final : public LookUi {
public:
    explicit EditorLookUi(EditorBridge& editor) : editor_(editor) {}
    void set_mouse_look(bool active, float x, float y) override {
        editor_.set_mouse_look(active, x, y);
    }
    void process_event(const SDL_Event& event) override { editor_.process_event(event); }

private:
    EditorBridge& editor_;
};
#endif

} // namespace

Application::Platform::~Platform() {
    if (window != nullptr) SDL_DestroyWindow(window);
    if (sdl_initialized) SDL_Quit();
}

Application::Application(AppConfig config)
    : config_(std::move(config)), capture_settle_(config_.settle_timeout_s) {}

Application::~Application() {
    // ---- Teardown ----------------------------------------------------------
    // GPU objects are freed by the members' destructors (reverse declaration
    // order: subsystems, then the swapchain, allocator and device, then the
    // window and SDL). Wait for the GPU first and release the frame sync and
    // the swapchain explicitly; the device owns the surface and destroys it
    // after the swapchain and before the instance.
    if (device_.handle() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_.handle());
        world_.shutdown(); // waits for a running terrain job, frees its upload pool
        renderer_.destroy_frame_sync();
        window_swapchain_ = nullptr;
        present_target_.reset(); // destroy the swapchain before the surface
    }
}

int Application::run() {
    // R4: the frame profiler records the main thread's zones; each loop
    // iteration is one profiler frame.
    QUAT_THREAD_NAME("main");
    engine::core::profiler().bind_current_thread();
    install_crash_reports(); // A14.2: first, so anything after can crash with a report
    if (!config_.config_error.empty()) { // before any window or device exists
        std::fprintf(stderr, "[fatal] %s\n", config_.config_error.c_str());
        return 1;
    }
    if (!init_platform() || !init_subsystems()) return 1;
    while (pump_events() && run_frame()) {
        pipeline_cache_.autosave(std::chrono::steady_clock::now());
        QUAT_FRAME_MARK();
    }
    if (const std::optional<GpuFault>& fault = renderer_.gpu_fault()) {
        // The driver's cache data after a device loss is not to be trusted:
        // keep the file from the last good save.
        pipeline_cache_.disable_persistence();
        const int status = handle_gpu_fault_exit(*fault);
        if (fault->kind == GpuFaultKind::hang) {
            // A hung GPU may never go idle: teardown would wait on it
            // forever. The recovery save is written and the log flushed.
            std::_Exit(status);
        }
        return status;
    }
    report_stats();
    if (const std::uint64_t failed = renderer_.capture_failures(); failed != 0) {
        std::fprintf(stderr, "[fatal] %llu frame(s) of QUAT_SCREENSHOT_SEQUENCE could not be written\n",
                     static_cast<unsigned long long>(failed));
        return 1;
    }
    return 0;
}

int Application::handle_gpu_fault_exit(const GpuFault& fault) {
    engine::scene::SceneEnvironment environment;
    environment.hdri = renderer_.hdri_status().path;
    const RecoveryInputs recovery{.scene = &scene_,
                                  .edit_snapshot = play_mode_.edit_snapshot(),
                                  .render_settings = &renderer_.render_settings(),
                                  .environment = &environment};
    const auto& last_change = pipeline_cache_.last_change();
    return handle_gpu_fault(fault, device_, last_change ? &*last_change : nullptr, presented_,
                            recovery, project_root());
}

bool Application::init_platform() {
    // Before SDL_Init: the window's Wayland app_id / X11 WM_CLASS come from
    // it, and the desktop matches them to the .desktop entry for the icon.
    if (!SDL_SetAppMetadata(config_.window_title.c_str(), nullptr, config_.app_id.c_str())) {
        std::fprintf(stderr, "[warn] SDL_SetAppMetadata failed: %s\n", SDL_GetError());
    }
    const PresentMode mode = config_.headless ? PresentMode::headless : PresentMode::window;
    if (const char* driver = sdl_video_driver(mode); driver != nullptr) {
        // Headless (S11.3): SDL's offscreen driver gives a window with a size
        // and events but no display; nothing presents to it. Over any
        // SDL_VIDEO_DRIVER in the environment: headless never opens a display.
        SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, driver, SDL_HINT_OVERRIDE);
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed (%s present mode): %s", present_mode_name(mode),
                SDL_GetError());
        return false;
    }
    platform_.sdl_initialized = true;

    // HIGH_PIXEL_DENSITY: on Retina Macs and scaled Wayland outputs the
    // framebuffer gets every physical pixel (SDL_GetWindowSizeInPixels is
    // the window's point size x its pixel density); without it the OS
    // renders the window at 1x and upscales it, blurring the scene and the
    // UI. On Windows and X11 windows are already sized in pixels.
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    // Headless renders at the requested size: no Vulkan surface, and no
    // fullscreen (the offscreen driver's display size is arbitrary).
    if (mode == PresentMode::window) flags |= SDL_WINDOW_VULKAN;
    if (config_.fullscreen && mode == PresentMode::window) flags |= SDL_WINDOW_FULLSCREEN;
    platform_.window = SDL_CreateWindow(config_.window_title.c_str(), config_.window_width,
                                        config_.window_height, flags);
    if (platform_.window == nullptr) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }
    if (config_.window_icon) {
        if (auto icon = set_window_icon(platform_.window, *config_.window_icon, config_.window_icon_root); !icon) {
            std::fprintf(stderr, "[warn] %s\n", icon.error().message.c_str());
        }
    } else if (std::error_code ec;
               std::filesystem::is_regular_file(default_window_icon(data_root()), ec)) {
        // The quat-3d icon, as on the executable and the app bundle (#236). A
        // game package without the engine's assets simply has none.
        if (auto icon = set_window_icon(platform_.window, default_window_icon(data_root()));
            !icon) {
            std::fprintf(stderr, "[warn] %s\n", icon.error().message.c_str());
        }
    }

    // Headless: a surface-less device (any GPU that draws), as the GPU
    // tests use. Windowed: the surface is created between the instance and
    // the physical device choice, so only a GPU that can present to this
    // window is picked.
    engine::rhi::Device::CreateInfo device_info{
        .enable_validation = k_enable_validation,
        .application_name = config_.window_title.c_str(),
    };
    if (mode == PresentMode::window) {
        Uint32 sdl_ext_count = 0;
        const char* const* sdl_extensions = SDL_Vulkan_GetInstanceExtensions(&sdl_ext_count);
        if (sdl_extensions == nullptr) {
            SDL_Log("SDL_Vulkan_GetInstanceExtensions failed: %s", SDL_GetError());
            return false;
        }
        device_info.instance_extensions = {sdl_extensions, sdl_ext_count};
        SDL_Window* window = platform_.window;
        device_info.create_surface =
            [window](VkInstance instance) -> std::expected<VkSurfaceKHR, engine::core::Error> {
            VkSurfaceKHR surface = VK_NULL_HANDLE;
            if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface)) {
                return std::unexpected(engine::core::Error{
                    std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError()});
            }
            return surface;
        };
    }
    auto device_result = engine::rhi::Device::create(device_info);
    if (!device_result) {
        std::fprintf(stderr, "[fatal] device creation failed: %s\n",
                     device_result.error().message.c_str());
        return false;
    }
    device_ = std::move(*device_result);

    auto allocator_result = engine::rhi::GpuAllocator::create(device_);
    if (!allocator_result) {
        std::fprintf(stderr, "[fatal] allocator creation failed: %s\n",
                     allocator_result.error().message.c_str());
        return false;
    }
    allocator_ = std::move(*allocator_result);

    // QUAT_NO_MUTABLE_SWAPCHAIN=1: behave as a driver without
    // VK_KHR_swapchain_mutable_format, so the editor UI takes its
    // copy-composite fallback (checking it on a machine that has the extension).
    const bool no_mutable = std::getenv("QUAT_NO_MUTABLE_SWAPCHAIN") != nullptr;
    if (no_mutable) device_.simulate_missing_swapchain_mutable_format(true);
    auto targets = create_present_targets(mode, device_, allocator_,
                                          window_pixel_extent(platform_.window),
                                          k_frames_in_flight, !no_mutable);
    if (!targets) {
        std::fprintf(stderr, "[fatal] %s present target creation failed: %s\n",
                     present_mode_name(mode), targets.error().message.c_str());
        return false;
    }
    present_target_ = std::move(targets->target);
    window_swapchain_ = targets->window_swapchain;
    {
        // One line that tells a HiDPI problem apart from a rendering one: the
        // window's size in points, its density, and the swapchain in pixels
        // (2x the points on a Retina display).
        int pw = 0;
        int ph = 0;
        (void)SDL_GetWindowSize(platform_.window, &pw, &ph);
        const VkExtent2D e = present_target_->extent();
        std::fprintf(stderr,
                     "[app] swapchain %ux%u px for a %dx%d window (pixel density %.2f, "
                     "display scale %.2f)\n",
                     e.width, e.height, pw, ph,
                     static_cast<double>(SDL_GetWindowPixelDensity(platform_.window)),
                     static_cast<double>(SDL_GetWindowDisplayScale(platform_.window)));
    }
    return true;
}

bool Application::init_subsystems() {
    // ---- Deferred renderer + demo scene ------------------------------------
    engine::rhi::PipelineCacheOptions cache_options;
    if (config_.pipeline_cache_persist) {
        auto file = engine::rhi::pipeline_cache_file_for(
            device_, config_.pipeline_cache_dir, engine::rhi::PipelineCacheDirEnv::from_process());
        if (file) {
            cache_options.file = std::move(*file);
        } else {
            std::fprintf(stderr, "[warn] pipeline cache not persisted: %s\n",
                         file.error().message.c_str());
        }
    }
    auto pipeline_cache = engine::rhi::PipelineCache::create(device_, std::move(cache_options));
    if (!pipeline_cache) {
        std::fprintf(stderr, "[fatal] %s: %s\n", "pipeline cache creation failed",
                     pipeline_cache.error().message.c_str());
        return false;
    }
    pipeline_cache_ = std::move(*pipeline_cache);
    // Pipeline-cache paths are UTF-8 strings (opened via path_from_utf8).
    shader_dir_ = engine::core::path_to_utf8(cooked_shader_dir());
    if (config_.shader_hot_reload) { // R2; never in the game player
        shader_reload_ = engine::rhi::ShaderHotReload::create_from_environment(
            pipeline_cache_, data_root() / "assets" / "shaders", cooked_shader_dir());
    }
    const VkDevice vk_device = device_.handle();

    // One-time transfer context for setup uploads (demo mesh/material + each
    // pass's fallback resources). Destroyed once setup completes.
    VkCommandPool setup_pool = VK_NULL_HANDLE;
    {
        VkCommandPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        // Graphics family: mip-generation blits (vkCmdBlitImage) are only legal
        // on a graphics-capable queue.
        info.queueFamilyIndex = device_.queue_families().graphics;
        vkCreateCommandPool(vk_device, &info, nullptr, &setup_pool);
    }
    const engine::rhi::TransferContext setup_transfer{vk_device, setup_pool,
                                                      device_.graphics_queue(),
                                                      device_.max_sampler_anisotropy(),
                                                      device_.texture_caps()};

    bool with_ui = false;
#ifdef ENGINE_EDITOR
    // Editor shell (ImGui context + SDL3 input backend). Created before the
    // frame slots: each slot's ImGuiPass uploads the font atlas of this
    // context. QUAT_NO_UI=1 disables it (deterministic headless renders).
    editor_.create(platform_.window, config_.editor_ui);
    with_ui = editor_.active();
#endif

    // Per-frame-in-flight deferred chains + shared temporal state.
    const bool frames_ok = renderer_.create_passes(device_, allocator_, pipeline_cache_,
                                                   setup_transfer, shader_dir_, *present_target_,
                                                   with_ui);

    // QUAT_GLTF=<path> instantiates a real glTF scene graph; otherwise a
    // spinning demo cube stands in (see demo_scenes.hpp).
    // A game's start scene (quat-player) replaces the demo scenes and
    // brings its own look (render settings).
    attach_asset_identity(assets_, project_root(), data_root()); // before anything loads (E2.2)
    const bool scene_ok =
        world_.build_scene(scene_, assets_, allocator_, setup_transfer, project_root(),
                           renderer_.render_settings(), config_.start_scene);

    vkDestroyCommandPool(vk_device, setup_pool, nullptr);

    if (!frames_ok || !scene_ok) {
        std::fprintf(stderr, "[fatal] %s: %s\n", "deferred renderer setup failed",
                     "see [fatal] lines above");
        return false;
    }

    if (!world_.from_scene_file()) {
        add_default_lighting(scene_, !world_.from_gltf(), world_.demo_root());
    }
    // QUAT_TIME: a world clock places the sun before the sky is first baked.
    add_env_world_clock(scene_);
    add_env_season(scene_); // QUAT_SEASON: the clock's date and the weather (R25.1)
    add_env_weather(scene_, renderer_.render_settings()); // QUAT_WEATHER (R13.4 screenshots)
    // Atmosphere LUTs + dynamic IBL probe, lit by the scene's sun.
    renderer_.create_environment(scene_, pipeline_cache_, shader_dir_);
    renderer_.create_reflections(pipeline_cache_, shader_dir_); // R21: HDRI + SSR
    renderer_.create_gi(pipeline_cache_, shader_dir_);          // R15.1: probe-volume GI
    load_startup_hdri();
    // Terrain, networking (QUAT_HOST / QUAT_JOIN) and the QUAT_TERRAIN tile.
    world_.init(device_, allocator_, pipeline_cache_, shader_dir_, project_root(), data_root(),
                scene_);
    // Terrain layer texture sets (R26.2, #295): the game's own sets (project
    // folders, or its copy of a built-in set) first, else the engine's.
    world_.terrain_pass().set_texture_roots(project_root(), data_root());
    world_.set_dynamic_meshes(&renderer_.dynamic_meshes());

    // Free-fly view camera, seeded by framing the scene.
    // Issue #8: frame the demo content (not its ground plate) for the view it
    // renders into. The editor's Viewport panel is narrower than the window,
    // so its framing assumes at most 4:3.
    {
        const VkExtent2D extent = renderer_.present_extent();
        float aspect = extent.height == 0 ? 16.0F / 9.0F
                                          : static_cast<float>(extent.width) /
                                                static_cast<float>(extent.height);
        if (with_ui) aspect = std::min(aspect, 4.0F / 3.0F);
        FlyCamera::Start start{.physics_mode = world_.physics_mode(),
                               .aspect = aspect,
                               .exclude = world_.framing_exclude()};
#ifdef ENGINE_EDITOR
        start.editor = true;
#endif
        // A game owns the camera it authors (view_owner.hpp).
        start.policy = ViewPolicy{.game_project = config_.game.has_value(),
                                  .debug_free_camera = config_.debug_free_camera};
        camera_ = FlyCamera::create(scene_, start);
    }

    // ---- Per-frame command + sync resources --------------------------------
    if (!renderer_.create_frame_sync(
            config_.gpu_timeout_ns.value_or(FrameFences::k_default_timeout_ns))) {
        return false;
    }
    renderer_.set_screenshot_path(config_.screenshot_path);
    renderer_.set_capture_sequence(config_.screenshot_sequence);
    // VK_ERROR_SURFACE_LOST_KHR: a new surface from the same window (#234).
    // Headless has no surface to lose.
    if (window_swapchain_ != nullptr) {
        renderer_.set_window_surface([this] { return device_.recreate_surface(); },
                                     [this](VkSurfaceKHR surface) {
                                         window_swapchain_->set_surface(surface);
                                     });
    }
    display_watch_.reset(query_window_display(platform_.window));
    renderer_.set_settle_exposure(config_.settle_exposure);
    // A reproducible run (a fixed frame time, which every bounded run has)
    // takes asynchronous results on a fixed poll, not whenever a worker
    // thread finishes (#529).
    engine::core::set_async_lockstep(config_.fixed_dt.has_value());
    renderer_.set_tonemap_override(config_.tonemap_override);

    frame_timer_.skip(SDL_GetTicksNS()); // setup time is not frame time
    init_scripts();
    connect_remote();
    world_.init_audio(project_root());
#ifdef ENGINE_EDITOR
    editor_.bind({.device = &device_,
                  .allocator = &allocator_,
                  .assets = &assets_,
                  .scene = &scene_,
                  .history = &edit_history_,
                  .world = &world_,
                  .camera = &camera_,
                  .play_mode = &play_mode_,
                  .debug_overlays = &debug_overlays_.overlays(),
                  .shader_reload = shader_reload_.get(),
                  .render_settings = &renderer_.render_settings(),
                  .reset_temporal = [this] { renderer_.reset_temporal(); },
                  .hdri_info = [this] { return hdri_info(); },
                  .set_hdri = [this](const std::string& relative) {
                      return renderer_.set_hdri(relative, project_root());
                  },
                  .remote = &*remote_,
                  .game = config_.game ? &*config_.game : nullptr,
                  .build_job = &build_job_});
    // The editor shows colliders, the navmesh and patrol routes by default,
    // as it did before they moved to the renderer (#277); a game without the
    // editor UI starts with every overlay off.
    if (editor_.active()) {
        engine::scene::DebugOverlays& overlays = debug_overlays_.overlays();
        overlays.colliders = true;
        overlays.navmesh = true;
        overlays.routes = true;
    }
#endif
    world_.start_network(scene_); // last: see WorldRuntime::start_network
    return true;
}

void Application::init_scripts() {
    input_.init();
    input_runtime_.init(project_root(), user_input_file());
    if (config_.modules) { // G17.1: before the scripts, which take their Lua modules
        if (auto ok = config_.modules->apply_input(input_runtime_.actions()); !ok) {
            engine::core::log(engine::core::LogLevel::error, "game", "module input actions: {}",
                              ok.error().message);
        }
        world_.modules().bind(config_.modules.get(), &input_runtime_.actions(), &assets_, project_root());
    }
    engine::script::ScriptServices services;
    services.input = &input_.state();
    services.actions = &input_runtime_.actions();
    services.spawn_model = [this](const std::filesystem::path& absolute) {
        return remote_->spawn_model(absolute);
    };
#if !defined(QUAT_SHIPPING)
    // The bridge (and so the terrain source) is compiled out of shipping
    // builds: without it rts.map.* from Lua reports itself unavailable instead
    // of baking a map with no terrain.
    services.rts_map_terrain = [this] { return remote_->rts_map_terrain(); };
#endif
    // Script breakpoints and watches (#331) stop the game by pausing it.
    services.sim_clock = &remote_->sim_clock();
    services.engine_root = data_root();
    world_.init_scripts(project_root(), std::move(services));
    // Start in Play (the transition runs on the first frame) for QUAT_PLAY=1
    // and, without the editor, for a QUAT_SCENE game. The showcase, glTF and
    // screenshot runs stay static; the physics / character demos own their
    // world and have no play mode.
    bool play_on_start = std::getenv("QUAT_PLAY") != nullptr;
#ifndef ENGINE_EDITOR
    play_on_start = play_on_start || world_.from_scene_file();
#endif
    if (play_on_start && !world_.has_demo_physics()) *play_mode_.request() = true;
}

#if !defined(QUAT_SHIPPING)
engine::remote::HdriInfo Application::hdri_info() const {
    const HdriStatus& s = renderer_.hdri_status();
    const engine::renderer::HdriSun* sun = renderer_.hdri_sun();
    // `loaded` and `sun` are what the frame lights with (scene::resolve_sun).
    return engine::remote::HdriInfo{s.path, sun != nullptr, s.width, s.height,
                                    sun != nullptr ? *sun : engine::renderer::HdriSun{}, s.error};
}
#endif // !QUAT_SHIPPING

void Application::load_startup_hdri() {
    std::string hdri = world_.startup_environment().hdri;
    if (const char* env = std::getenv("QUAT_HDRI"); env != nullptr && *env != '\0') {
        hdri = env;
        renderer_.render_settings().environment.source =
            static_cast<int>(engine::renderer::SkySource::hdri);
    }
    if (!hdri.empty()) (void)renderer_.set_hdri(hdri, project_root()); // failures are logged
}

void Application::connect_remote() {
    // Remote control (ROADMAP A2/A3): QUAT_REMOTE=<port> opens the loopback
    // JSON-RPC endpoint the quat-mcp bridge talks to (always token-protected:
    // QUAT_REMOTE_TOKEN or a generated one in a user-only token file). The
    // bridge also resolves Primitive components
    // every frame, endpoint or not. See src/app/remote_bridge.hpp.
    RemoteBridgeTargets remote_targets;
    remote_targets.device = &device_;
    remote_targets.allocator = &allocator_;
    remote_targets.assets = &assets_;
    remote_targets.scene = &scene_;
    remote_targets.history = &edit_history_;
    remote_targets.frame_counter = &presented_;
    remote_targets.cam_pos = &camera_.pos;
    remote_targets.cam_yaw = &camera_.yaw;
    remote_targets.cam_pitch = &camera_.pitch;
    remote_targets.cam_fov_y = &camera_.fov_y;
    remote_targets.cam_lens = &camera_.lens;
    remote_targets.cam_near_override = &camera_.near_override;
    remote_targets.cam_far_override = &camera_.far_override;
    remote_targets.cam_derived_clip = &camera_.derived_clip();
    remote_targets.cam_owner = &camera_.owner();
    remote_targets.render_settings = &renderer_.render_settings();
    remote_targets.wind_clock = [this] { return renderer_.wind_clock(); };
    remote_targets.material_overrides = &renderer_.material_overrides();
    remote_targets.dynamic_meshes = &renderer_.dynamic_meshes();
    remote_targets.reset_temporal = [this] { renderer_.reset_temporal(); };
    remote_targets.mouse_captured = [this] { return camera_.looking(); };
    remote_targets.release_mouse = [this] { // as the right button's release does (#235)
        if (!camera_.looking()) return;
        const auto anchor = camera_.look_anchor();
        camera_.end_look(platform_.window, true);
#ifdef ENGINE_EDITOR
        editor_.set_mouse_look(false, anchor[0], anchor[1]);
#else
        (void)anchor;
#endif
    };
    remote_targets.input = &input_runtime_;
    remote_targets.viewing_game_camera = [this] {
#ifdef ENGINE_EDITOR
        return editor_.through_scene_camera();
#else
        return !camera_.renders_own_view() &&
               engine::scene::find_active_camera(scene_.registry()) != entt::null;
#endif
    };
    remote_targets.view_aspect = [this] {
        VkExtent2D e = renderer_.present_extent();
#ifdef ENGINE_EDITOR
        e = editor_.scene_extent(e);
#endif
        return e.height == 0 ? 0.0F : static_cast<float>(e.width) / static_cast<float>(e.height);
    };
    world_.fill_remote_targets(remote_targets);
#if !defined(QUAT_SHIPPING)
    // environment.* HDRI control (R21), remote control only.
    remote_targets.hdri_info = [this] { return hdri_info(); };
    remote_targets.set_hdri = [this](const std::string& relative) {
        return renderer_.set_hdri(relative, project_root());
    };
    // terrain.status only (remote control): wired here, not in WorldRuntime,
    // whose library the shipping player shares with quat-player.
    remote_targets.terrain_status = [this] { return world_.terrain_status(); };
    // biome.status (R14.4), remote control only as terrain.status.
    remote_targets.biome_status = [this] {
        engine::remote::BiomeRuntimeStatus out;
        const BiomeRuntime* biome = world_.biome();
        const engine::renderer::BiomePlacePass* pass = biome != nullptr ? biome->pass() : nullptr;
        if (pass == nullptr) return out;
        const auto& st = pass->stats();
        out.active = st.jobs > 0;
        out.jobs = st.jobs;
        out.placed = st.placed;
        out.dropped = st.dropped;
        out.instances = st.instances;
        out.chunks = st.chunks;
        out.budget_chunks = pass->planner().config().budget_chunks;
        out.chunk_instances = engine::scene::k_biome_chunk_instances;
        out.counting = st.counting;
        out.writing = st.writing;
        if (const engine::renderer::BiomeArena* arena = biome->arena()) {
            out.arena_capacity = arena->stats().capacity;
            out.arena_limit = std::uint64_t{arena->max_chunks()} * engine::scene::k_biome_chunk_instances;
            out.arena_error = arena->error();
            out.arena_used = arena->stats().used;
            out.arena_waiting = arena->stats().waiting;
            out.wind_records = arena->stats().wind_records;
            out.wind_dropped = arena->stats().wind_dropped;
        }
        out.unresolved = biome->unresolved();
        return out;
    };
    remote_targets.net_status = [this] {
        return net_status_of(world_.net(), world_.character_entity());
    };
    remote_targets.gi_status = [this] {
        const engine::renderer::GiSettings& gi = renderer_.render_settings().gi;
        const engine::renderer::GiSpacingStatus& spacing = renderer_.gi_spacing_status();
        engine::remote::GiStatus s;
        s.enabled = gi.enabled;
        s.automatic = gi.auto_spacing();
        s.frozen = spacing.frozen;
        s.measured = spacing.measured;
        s.free_height_m = spacing.free_height_m;
        // Auto: what the chooser picked (the default before its first frame).
        s.spacing_m = gi.auto_spacing() ? spacing.spacing_m : gi.spacing_m();
        s.limited = gi.auto_spacing() && spacing.limited;
        s.wanted_spacing_m = gi.auto_spacing() ? spacing.wanted_spacing_m : s.spacing_m;
        const engine::renderer::GiSettings run = gi.auto_spacing()
            ? engine::renderer::gi_settings_with_spacing(gi, s.spacing_m)
            : gi;
        s.probes_xz = static_cast<std::uint32_t>(run.sanitized().probes_xz);
        s.probes_y = static_cast<std::uint32_t>(run.sanitized().probes_y);
        s.cascades = static_cast<std::uint32_t>(run.sanitized().cascades);
        const engine::renderer::GiCost cost = engine::renderer::gi_cost(run);
        s.probes_per_cascade = cost.probes_per_cascade;
        s.rays_per_frame = cost.rays_per_frame;
        return s;
    };
    remote_targets.device_input = &device_injection_; // input.inject_device (#276)
#endif
    remote_targets.play = world_.has_demo_physics() ? nullptr : play_mode_.request();
#ifdef ENGINE_EDITOR
    editor_.fill_remote_targets(remote_targets);
#endif
    remote_targets.shader_reload = shader_reload_.get(); // A6: shader.create / update compile
    remote_targets.project_root = project_root();
    remote_targets.engine_root = data_root();
    // Game projects (P4): project.info / project.build; shipping packages
    // keep the endpoint closed whatever QUAT_REMOTE says.
    remote_targets.allow_endpoint = config_.remote_allowed;
    remote_targets.game = config_.game ? &*config_.game : nullptr;
    remote_targets.build_job = &build_job_;
    remote_targets.debug_overlays = &debug_overlays_.overlays(); // debug.overlays (#277)
    remote_.emplace(std::move(remote_targets), k_frames_in_flight);
}

bool Application::pump_events() {
    camera_.begin_input(); // per-frame accumulated mouse-look delta
    input_.begin_frame();
    bool running = true;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        // Mouse look first: the right-button press that starts a look over
        // the viewport, and everything until its release, belong to the
        // camera, not to the UI (#235; the order is route_look_event's).
        bool    accept_clicks = true;
        LookUi* look_ui = nullptr;
#ifdef ENGINE_EDITOR
        accept_clicks = editor_.camera_accepts_clicks();
        EditorLookUi editor_look_ui(editor_);
        look_ui = &editor_look_ui;
#endif
        route_look_event(camera_, look_ui, event, platform_.window, accept_clicks);
        input_.process_event(event);
        switch (event.type) {
        case SDL_EVENT_QUIT:
            running = false;
            break;
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_ESCAPE) running = false;
            break;
        // A resize, a move to another display, or a change of its scale
        // (Retina <-> standard, a DisplayLink screen): the surface's
        // capabilities, extent and scale are queried again (#234).
        // ensure_swapchain also compares the window's pixel size every frame
        // (rhi::swapchain_is_stale).
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            on_surface_event(event);
            break;
        default:
            break;
        }
    }
    bool keyboard_blocked = false;
    bool pointer_blocked = false;
#ifdef ENGINE_EDITOR
    keyboard_blocked = editor_.keyboard_captured();
    pointer_blocked = !editor_.camera_accepts_clicks(); // over a panel, not the viewport
#endif
    input_.sample(platform_.window, keyboard_blocked, pointer_blocked);
#ifdef ENGINE_EDITOR
    // Pointer positions and edge zones are measured on the Viewport panel.
    if (const auto rect = editor_.viewport_rect(); editor_.active() && rect[2] > rect[0]) {
        input_.set_viewport({rect[0], rect[1]}, {rect[2] - rect[0], rect[3] - rect[1]});
    }
#endif
    return running;
}

void Application::on_surface_event(const SDL_Event& event) {
    const std::optional<SurfaceEventKind> kind = surface_event_kind(event);
    if (!kind) return;
    const DisplayWatch::Outcome out =
        display_watch_.on_event(*kind, query_window_display(platform_.window));
    if (out.log_line) std::fprintf(stderr, "%s\n", out.log_line->c_str());
    if (out.rebuild_swapchain) renderer_.request_swapchain_recreate();
}

bool Application::run_frame() {
    // Remote-control requests (and primitive resolution) run here: after
    // input, before play-mode transitions, scene file requests and the
    // scene tick.
    {
        // Last frame's scene changes (editor, scripts, remote requests, Play /
        // Stop) reach the event ring before this frame's requests read it,
        // coalesced into at most one event per entity (A11.2).
        QUAT_ZONE_N("scene_changes");
        if (auto* log = engine::scene::change_log(scene_.registry()); log != nullptr) {
            (void)log->flush(engine::core::scene_event_ring(), frame_time_sum_);
        }
    }
    // The undo history's frame (E1): edits record while the scene is edited, a
    // scene load nobody here made forgets the history, and the swap a Play or
    // Stop of the last frame made does not.
    {
        const bool playing = play_mode_.active();
        edit_history_.begin_frame(&scene_, !playing, playing != history_was_playing_);
        history_was_playing_ = playing;
    }
    remote_->poll();
#if !defined(QUAT_SHIPPING)
    // Device input injected over remote control (#276) joins this frame's
    // sampled state before actions and scripts read it.
    input_.apply(device_injection_);
#endif
#ifdef ENGINE_EDITOR
    {
        QUAT_ZONE_N("editor_begin");
        editor_.begin_frame(); // UI frame + Play/Stop, save/load, instantiate
    }
#else
    // Play/Stop requested by sim.play / sim.stop; a transition swaps worlds,
    // so no temporal history carries across.
    if (world_.apply_play(play_mode_, scene_)) renderer_.reset_temporal();
#endif

    const VkExtent2D pixel_extent = window_pixel_extent(platform_.window);
    // Minimised, or a surface with no area (mid-move between displays):
    // nothing to draw.
    const auto skip_unrendered = [this] {
#ifdef ENGINE_EDITOR
        editor_.abandon_frame(); // the UI frame begun above is not drawn
#endif
        SDL_Delay(10);
        // Time spent minimised is not frame time (#61): without this the first
        // frame after restore would advance everything by the whole gap.
        frame_timer_.skip(SDL_GetTicksNS());
        run_unrendered_step();
        remote_->expire_picks(/*drawing=*/false); // no frame will answer them
        return true;
    };
    if (pixel_extent.width == 0 || pixel_extent.height == 0) return skip_unrendered();
    switch (renderer_.ensure_swapchain(pixel_extent)) {
    case FrameRenderer::SwapchainState::ready: break;
    case FrameRenderer::SwapchainState::paused: return skip_unrendered();
    case FrameRenderer::SwapchainState::failed: return false;
    }
    renderer_.set_pixel_density(SDL_GetWindowPixelDensity(platform_.window));

    const auto waited = renderer_.wait_for_slot();
    if (!waited) return false; // GPU fault: run() takes the device-loss path
    const std::uint32_t slot = *waited;
    remote_->release_retired(); // the slot's frame is done: free what it read
    if (shader_reload_) shader_reload_->update(presented_); // R2: swap rebuilt pipelines
    remote_->on_frame_complete(slot); // the slot's screenshot readback landed
    if (const std::optional<PickAnswer> pick = renderer_.take_pick(slot)) {
        remote_->answer_pick(*pick); // and its render.pick readback
    }
    remote_->expire_picks(/*drawing=*/true);
    switch (renderer_.acquire_and_begin()) {
    case FrameRenderer::Acquire::retry:
#ifdef ENGINE_EDITOR
        editor_.abandon_frame();
#endif
        frame_timer_.skip(SDL_GetTicksNS());
        return true;
    case FrameRenderer::Acquire::failed: return false;
    case FrameRenderer::Acquire::ok: break;
    }

    // The scene renders at `draw_extent`; the swapchain presents at
    // `present_extent`. They differ only in editor mode, where the scene
    // fills the Viewport panel (sized by last frame's UI) instead of the
    // whole window.
    VkExtent2D draw_extent = renderer_.present_extent();
#ifdef ENGINE_EDITOR
    draw_extent = editor_.scene_extent(draw_extent);
#endif
    const float aspect =
        draw_extent.height == 0
            ? 1.0F
            : static_cast<float>(draw_extent.width) / static_cast<float>(draw_extent.height);

    // Measured frame time, or the fixed one of a reproducible run (#128); the
    // timer keeps ticking either way so switching modes never sees a gap.
    const float measured_dt = frame_timer_.tick(SDL_GetTicksNS());
    // The captured frame of a bounded run waits for asynchronous work
    // (capture_settle.hpp): while it holds, the frame renders with
    // simulation and render time frozen, so the capture shows the same world
    // however long the wait; only terrain transitions (tile fades) and the
    // render-frame index (rendered_: TAA jitter, sampling seeds) advance.
    const std::uint64_t max_frames = config_.max_frames;
    // A sequence settles before its first frame only: holding mid-range would
    // freeze the motion it records.
    const std::optional<CaptureSequence>& sequence = config_.screenshot_sequence;
    const bool in_sequence = sequence && sequence->contains(presented_);
    const bool capture_frame =
        sequence ? in_sequence && presented_ == sequence->first()
                 : max_frames != 0 && presented_ + 1 >= max_frames &&
                       config_.screenshot_path.has_value();
    const bool hold = capture_frame && capture_settle_.enabled() &&
                      world_.capture_holds(capture_settle_,
                                           static_cast<double>(SDL_GetTicksNS()) * 1e-9);
    const float run_dt = config_.fixed_dt.value_or(measured_dt);
    const float dt = capture_frame_dt(config_.fixed_dt, measured_dt, hold);
    renderer_.advance_time(dt);
    const float sim_dt = remote_->advance_sim(dt); // A5: pause / step / time scale

    const engine::scene::CameraMatrices cam = update_world(dt, sim_dt, aspect);
    // A screenshot with its own camera renders this frame from there (issue
    // #41); terrain streaming, audio and the editor UI stay with the user's view.
#if defined(QUAT_SHIPPING)
    const engine::scene::CameraMatrices& view = cam; // no remote screenshots
    const std::optional<engine::scene::DebugOverlays> shot_overlays;
#else
    const std::optional<engine::remote::CameraPose> shot = remote_->screenshot_view();
    const engine::scene::CameraMatrices view = shot ? shot_view(*shot, aspect) : cam;
    // A screenshot that names its overlays draws those this frame (#277).
    const std::optional<engine::scene::DebugOverlays> shot_overlays =
        remote_->screenshot_overlays();
#endif
    // A camera cut (a remote teleport, or a screenshot's own camera and the
    // frame returning from it): the temporal history restarts instead of
    // blending across the jump (R11).
    if (remote_->take_camera_cut()) renderer_.reset_temporal();
    const FrameScene frame_scene = renderer_.gather(scene_, view, draw_extent, rendered_);

    world_.update_terrain(scene_, cam.position, hold ? run_dt : dt); // fades go on
    camera_.pos.y += world_.take_demo_shift(); // the content moved onto the terrain (#7)
#ifdef ENGINE_EDITOR
    editor_.handle_ground_click();
#endif
    world_.service_navmesh_request(scene_);
    world_.service_rts_map_jobs(scene_, project_root());

    FrameInputs frame_inputs;
    frame_inputs.scene = &frame_scene;
    frame_inputs.registry = &scene_.registry();
    frame_inputs.cam = &view;
    frame_inputs.draw_extent = draw_extent;
    frame_inputs.dt = dt;
#ifdef ENGINE_EDITOR
    // The editor views through its fly camera unless Play uses the scene's.
    if (!editor_.through_scene_camera()) frame_inputs.view_lens = &camera_.lens;
#else
    if (camera_.renders_own_view()) frame_inputs.view_lens = &camera_.lens;
#endif
#if !defined(QUAT_SHIPPING)
    // render.pick (#333) picks what the user's view shows: never on a frame
    // rendered from a screenshot's own camera.
    if (!shot) frame_inputs.pick = remote_->pick_query();
#endif
    frame_inputs.debug_lines =
        debug_overlays_.collect(scene_.registry(), &world_.navmesh().mesh, shot_overlays);
    frame_inputs.grass = world_.grass();
    frame_inputs.biome = world_.biome();
    frame_inputs.decals = world_.decals();
    frame_inputs.particles = world_.particles();
    if (PrecipitationRuntime* precipitation = world_.precipitation()) {
        precipitation->collect_requests(scene_.registry()); // weather.strike (R13.2)
        frame_inputs.precipitation = precipitation;
    } else {
        // No precipitation runtime (headless): drop weather.strike requests
        // rather than let them pile up and all fire once one exists.
        engine::scene::discard_lightning_requests(scene_.registry());
    }
    frame_inputs.sim_dt = sim_dt;
    if (world_.terrain_drawable()) {
        frame_inputs.terrain = &world_.terrain_pass();
        frame_inputs.terrain_anchor = world_.terrain_anchor();
        frame_inputs.terrain_snowline = world_.terrain_snowline();
    }
#ifdef ENGINE_EDITOR
    frame_inputs.build_ui = [&]() {
        QUAT_ZONE_N("editor_ui");
        // record() calls this after batching, so the count is this frame's.
        return editor_.build_ui(dt, static_cast<int>(renderer_.draw_count()),
                                renderer_.render_extent(), renderer_.draw_extent(), cam,
                                camera_.looking());
    };
#endif
    if (!renderer_.record(frame_inputs)) return false;
    // A5 debug.stats: the frame's submitted draws, counted after batching.
    remote_->note_draws(renderer_.draw_count());
    remote_->note_resolution(renderer_.render_extent(), renderer_.draw_extent());

    remote_->record_capture(renderer_.command_buffer(), renderer_.frame_slot(),
                            renderer_.capture_source());

    // The single capture is the run's last frame; a sequence captures each
    // frame of its range (never a held one: it is not presented as a frame).
    const bool single_frame = !sequence && max_frames != 0 && presented_ + 1 >= max_frames && !hold;
    const std::optional<std::uint64_t> sequence_frame =
        in_sequence && !hold ? std::optional<std::uint64_t>(presented_) : std::nullopt;
    if (!renderer_.submit_and_present(single_frame, sequence_frame)) {
        return false;
    }
    ++rendered_;
    if (hold) return true; // the captured frame is still ahead: the world stays put
    if (capture_frame && capture_settle_.enabled()) {
        report_capture_settle(sequence ? sequence->path_for(sequence->first())
                                       : *config_.screenshot_path,
                              capture_settle_);
    }

    // Average frame time over the run, skipping the first frame (it carries
    // one-time pipeline/descriptor warmup). Reported at exit.
    if (presented_ > 0) {
        frame_time_sum_ += measured_dt; // real cost, also in fixed-dt runs
        frame_time_samples_ += 1;
    }
    // Advances every frame (audit A1): drives TAA jitter, the demo cube,
    // frame stats and engine.info — not only QUAT_MAX_FRAMES runs.
    ++presented_;
    return max_frames == 0 || presented_ < max_frames;
}

void Application::run_unrendered_step() {
    // Only a queued debug.step advances the clock here, so real-time
    // simulation stays frozen while minimised but a stepping remote caller
    // still gets its reply. No camera input or audio: nothing is shown.
    const float sim_dt = remote_->advance_sim_unrendered();
    if (sim_dt <= 0.0F) return;
    const std::optional<PlayStep> play = play_step();
    world_.simulate(scene_, presented_, 0.0F, sim_dt, play ? &*play : nullptr);
}

std::optional<PlayStep> Application::play_step() const {
#ifdef ENGINE_EDITOR
    return editor_.play_step(camera_.pos);
#else
    if (!play_mode_.active()) return std::nullopt;
    return PlayStep{.use_scene_camera = true, .fly_camera_pos = camera_.pos};
#endif
}

engine::scene::CameraMatrices Application::update_world(float dt, float sim_dt, float aspect) {
    QUAT_ZONE_N("update_world");
    const bool character_mode = world_.character_mode();
    input_runtime_.update(input_.state(), dt, view_yaw_); // G5: once per frame

    // Free-fly camera: right-drag looks, WASD moves, Q/E down/up, Shift = fast.
    camera_.apply_look();
    FlyInputGate gate;
#ifdef ENGINE_EDITOR
    gate = editor_.input_gate(camera_.looking(), character_mode);
#endif
    // Without the editor, a game that owns its camera gets no fly movement
    // and no character wish here: its input actions (G5) are its only
    // movement input (FlyCamera ignores the keys, view_owner.hpp).
    const FlyAxes axes = fly_axes(input_.state(), gate);
    if (character_mode) {
        world_.drive_character(scene_, camera_.character_wish(axes), dt);
    } else {
        camera_.fly(scene_, axes, dt);
    }

    // Camera rigs (G15.1) before the scene tick resolves their transforms.
    // They take input only while the game view is live, so the editor's fly
    // camera and a rig never share WASD.
#ifdef ENGINE_EDITOR
    const bool rig_input = editor_.playing() && editor_.through_scene_camera();
#else
    const bool rig_input = true;
#endif
    input_runtime_.update_rigs(scene_, world_.ground_height(), world_.simulated_physics(), rig_input, dt);
    // Follow rigs (G15.2) run inside the simulation, after the player moved.
    world_.set_view_input(rig_input ? &input_runtime_.actions() : nullptr);

    const std::optional<PlayStep> play = play_step();
    world_.simulate(scene_, presented_, dt, sim_dt, play ? &*play : nullptr);

    // Third-person follow camera, placed after the character has moved.
    if (character_mode) camera_.follow(scene_, world_.character_entity());
    update_view_clip();

#ifdef ENGINE_EDITOR
    // The editor's fly camera is the default view in BOTH modes — Play
    // must never take movement away from the user (old scene files also
    // carry stale "camera" entities that would hijack the view). The
    // menu-bar "Game camera" checkbox opts the play view into the scene's
    // active Camera entity (a camera parented to a moving object follows
    // it); it falls back to the fly camera when none is active.
    const engine::scene::CameraMatrices cam =
        editor_.through_scene_camera() ? engine::scene::camera_system(scene_.registry(), aspect)
                                       : camera_.matrices(aspect);
    world_.update_audio(scene_, cam.view, editor_.playing(), dt);
#else
    // The debug free camera (debug_free_camera) renders the view itself; the
    // game's camera keeps running untouched. Otherwise the scene's active
    // Camera is the view: the game's own, or the one the fly camera drives.
    const engine::scene::CameraMatrices cam =
        camera_.renders_own_view() ? camera_.matrices(aspect)
                                   : engine::scene::camera_system(scene_.registry(), aspect);
    world_.update_audio(scene_, cam.view, /*live=*/true, dt);
#endif
    // Switching the view to another camera is a cut: TAA / velocity must not
    // blend or reproject across it (R11).
#ifdef ENGINE_EDITOR
    const entt::entity view_camera = editor_.through_scene_camera()
                                         ? engine::scene::find_active_camera(scene_.registry())
                                         : entt::entity{entt::null};
#else
    const entt::entity view_camera = camera_.renders_own_view()
                                         ? entt::entity{entt::null}
                                         : engine::scene::find_active_camera(scene_.registry());
#endif
    // The view's heading, for next frame's camera_relative actions: the game's
    // camera's even while the debug free camera renders, so the game plays
    // as it would without it.
    glm::mat4 heading_view = cam.view;
#ifndef ENGINE_EDITOR
    if (camera_.renders_own_view() &&
        engine::scene::find_active_camera(scene_.registry()) != entt::null) {
        heading_view = engine::scene::camera_system(scene_.registry(), aspect).view;
    }
#endif
    const glm::vec3 view_forward = -glm::vec3(glm::inverse(heading_view)[2]);
    if (glm::length(glm::vec2(view_forward.x, view_forward.z)) > 1e-4F) {
        view_yaw_ = std::atan2(view_forward.z, view_forward.x);
    }
    if (view_camera != view_camera_) {
        view_camera_ = view_camera;
        renderer_.reset_temporal();
    }
    // A follow rig that cut (a teleported player, remote `immediate`) is a
    // camera cut too (G15.2).
    if (take_follow_cut(scene_.registry(), view_camera)) renderer_.reset_temporal();
    return cam;
}

#if !defined(QUAT_SHIPPING)
engine::scene::CameraMatrices Application::shot_view(const engine::remote::CameraPose& pose,
                                                     float aspect) const {
    // Clip planes derived for the shot's own position, with its overrides.
    const engine::scene::ViewExtent extent{.drawables = scene_bounds_,
                                           .terrain = world_.terrain_view_bounds(pose.position)};
    const engine::scene::ClipRange clip = engine::scene::apply_clip_overrides(
        engine::scene::derive_clip_range(pose.position, extent), pose.near_override,
        pose.far_override);
    return view_matrices(pose.position, glm::radians(pose.yaw_deg),
                         glm::radians(glm::clamp(pose.pitch_deg, -89.0F, 89.0F)),
                         glm::radians(pose.fov_deg), clip, aspect);
}
#endif // !QUAT_SHIPPING

void Application::update_view_clip() {
    // Scanning every drawable is cheap but not free: refresh the bounds a few
    // times a second (the far plane keeps a margin for what moved meanwhile).
    if (!scene_bounds_valid_ || presented_ - scene_bounds_frame_ >= k_bounds_refresh_frames) {
        scene_bounds_ = engine::scene::scene_draw_bounds(scene_.registry());
        scene_bounds_frame_ = presented_;
        scene_bounds_valid_ = true;
    }
    const engine::scene::ViewExtent extent{.drawables = scene_bounds_,
                                           .terrain = world_.terrain_view_bounds(camera_.pos)};
    camera_.set_derived_clip(scene_, engine::scene::derive_clip_range(camera_.pos, extent));
}

void Application::report_stats() const {
    if (frame_time_samples_ > 0) {
        const double avg_ms =
            frame_time_sum_ / static_cast<double>(frame_time_samples_) * 1000.0;
        std::fprintf(stderr, "[stats] avg frame %.2f ms (%.1f fps) over %llu frames\n", avg_ms,
                     avg_ms > 0.0 ? 1000.0 / avg_ms : 0.0,
                     static_cast<unsigned long long>(frame_time_samples_));
    }
}

} // namespace quat::app

