#include "app/world_runtime.hpp"

#include <algorithm>
#include <chrono>
#include <limits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <span>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "app/follow_rigs.hpp"
#include "app/frame_renderer.hpp" // k_frames_in_flight
#include "app/nav_bake.hpp"
#include "engine/scene/rts_map_job.hpp"
#include "engine/core/async_lockstep.hpp"
#include "engine/core/env.hpp"
#include "engine/core/profile.hpp"
#include "app/remote_bridge.hpp"
#include "engine/core/event_ring.hpp"
#include "engine/core/sim_clock.hpp"
#include "engine/scene/anim_state_machine.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/scene/dynamic_mesh.hpp"
#include "engine/scene/behavior.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/ground_placement.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/sim_session.hpp"
#include "engine/scene/spline.hpp"
#include "engine/scene/view_clip.hpp"
#include "engine/script/script_source.hpp"
#include "engine/terrain/budget.hpp"

namespace quat::app {

// A single debug step fits one physics update; longer frames are sliced.
static_assert(engine::core::SimClock::max_step_dt <= engine::physics::PhysicsWorld::max_update_dt);

WorldRuntime::WorldRuntime() {
    // Authoritative ground height at world (x, z): streamed tiles first,
    // then the single editing tile. Shared by kinematic nav agents (the
    // coarse navmesh floats off the real surface) and ground clicks.
    ground_height_at_ = [this](float x, float z) -> std::optional<float> {
        const std::optional<float> h =
            local_ground_height(x - terrain_anchor_.x, z - terrain_anchor_.z);
        if (!h) return std::nullopt;
        return terrain_anchor_.y + *h;
    };

    // Ground under a foot (FootIK): a physics raycast in the running world
    // (skipping the character's own colliders), else the terrain height.
    foot_probe_ = [this](const glm::vec3& origin, float length,
                         std::span<const entt::entity> ignore)
        -> std::optional<engine::animation::GroundHit> {
        const engine::physics::PhysicsWorld* world =
            play_physics_         ? &*play_physics_
            : demo_.physics_world ? &*demo_.physics_world
                                  : nullptr;
        if (world != nullptr) {
            std::vector<std::uint32_t>& owners = probe_owners_; // reused buffer
            owners.clear();
            for (const entt::entity e : ignore) {
                owners.push_back(static_cast<std::uint32_t>(entt::to_integral(e)));
            }
            if (const auto hit = world->cast_ray(origin, glm::vec3(0.0F, -1.0F, 0.0F), length,
                                                 false, owners)) {
                return engine::animation::GroundHit{hit->point, hit->normal};
            }
        }
        const std::optional<float> h = ground_height_at_(origin.x, origin.z);
        if (!h || *h > origin.y || *h < origin.y - length) return std::nullopt;
        constexpr float e = 0.25F; // normal from central differences
        const auto at = [&](float x, float z) { return ground_height_at_(x, z).value_or(*h); };
        const glm::vec3 normal = glm::normalize(
            glm::vec3(at(origin.x - e, origin.z) - at(origin.x + e, origin.z), 2.0F * e,
                      at(origin.x, origin.z - e) - at(origin.x, origin.z + e)));
        return engine::animation::GroundHit{glm::vec3(origin.x, *h, origin.z), normal};
    };
}

std::optional<float> WorldRuntime::local_ground_height(float lx, float lz) const {
    if (terrain_streamer_) {
        const float tile = terrain_streamer_->base().tile_size_m;
        const glm::ivec2 coord(static_cast<int>(std::floor(lx / tile + 0.5F)),
                               static_cast<int>(std::floor(lz / tile + 0.5F)));
        const auto it = terrain_streamer_->maps().find(coord);
        if (it == terrain_streamer_->maps().end()) return std::nullopt;
        const glm::vec3 org = terrain_streamer_->tile_origin(coord, glm::vec3(0.0F));
        return it->second.sample(lx - org.x, lz - org.z);
    }
    // While a regeneration job runs, the kept heightmap is the previous shape
    // (the job cleared Terrain::regenerate when it started): no heights.
    if (terrain_present_ && terrain_heightmap_.valid() && !terrain_job_.valid()) {
        const float size = terrain_heightmap_.tile_size_m;
        const float x = lx + size * 0.5F;
        const float z = lz + size * 0.5F;
        if (x < 0.0F || z < 0.0F || x > size || z > size) return std::nullopt;
        return terrain_heightmap_.sample(x, z);
    }
    return std::nullopt;
}

engine::remote::TerrainStatus WorldRuntime::terrain_status() const {
    engine::remote::TerrainStatus s;
    if (terrain_pass_.cdlod().valid()) s.patches = terrain_pass_.cdlod().patch_count().value_or(0);
    const auto grow = [&s](const glm::vec3& lo, const glm::vec3& hi) {
        s.bounds_min = s.has_bounds ? glm::min(s.bounds_min, lo) : lo;
        s.bounds_max = s.has_bounds ? glm::max(s.bounds_max, hi) : hi;
        s.has_bounds = true;
    };
    if (terrain_streamer_) {
        const int side = 2 * terrain_streamer_->radius() + 1;
        s.tiles_wanted = static_cast<std::uint32_t>(side * side);
        s.tiles_loaded = static_cast<std::uint32_t>(terrain_streamer_->maps().size());
        s.generating = s.tiles_loaded < s.tiles_wanted;
        const float t = terrain_streamer_->base().tile_size_m;
        for (const auto& [coord, map] : terrain_streamer_->maps()) {
            const glm::vec3 org = terrain_streamer_->tile_origin(coord, glm::vec3(0.0F));
            grow(glm::vec3(org.x, map.min_height, org.z),
                 glm::vec3(org.x + t, map.max_height, org.z + t));
        }
        if (terrain_far_) { // R27.2
            s.far_levels_wanted = terrain_far_->level_count();
            for (const auto& level : terrain_far_->levels()) {
                s.far_levels_loaded += level.map.valid() ? 1U : 0U;
            }
            s.horizon_m = terrain_far_reach_;
        }
        return s;
    }
    s.tiles_wanted = terrain_present_ ? 1U : 0U;
    s.generating = terrain_job_.valid();
    if (terrain_present_ && terrain_heightmap_.valid()) {
        s.tiles_loaded = 1;
        const float half = terrain_heightmap_.tile_size_m * 0.5F;
        grow(glm::vec3(-half, terrain_heightmap_.min_height, -half),
             glm::vec3(half, terrain_heightmap_.max_height, half));
    }
    return s;
}

WorldRuntime::~WorldRuntime() {
    shutdown();
}

bool WorldRuntime::build_scene(engine::scene::Scene& scene, engine::asset::AssetManager& assets,
                               engine::rhi::GpuAllocator& allocator,
                               const engine::rhi::TransferContext& setup_transfer,
                               const std::filesystem::path& project_root,
                               engine::renderer::RenderSettings& render_settings,
                               const std::optional<std::filesystem::path>& start_scene) {
    auto demo_result = build_demo_scene(scene, assets, allocator, setup_transfer, project_root,
                                        render_settings, start_scene);
    if (!demo_result) return false;
    demo_ = std::move(*demo_result);
    return true;
}

void WorldRuntime::init(const engine::rhi::Device& device, engine::rhi::GpuAllocator& allocator,
                        engine::rhi::PipelineCache& pipeline_cache, const std::string& shader_dir,
                        const std::filesystem::path& project_root,
                        const std::filesystem::path& engine_root, engine::scene::Scene& scene) {
    // Terrain (Phase 12): the pass owns the heightmap texture + LOD index
    // buffers; the frame loop generates async whenever a Terrain component
    // asks and uploads the result here. Uploads need a transfer pool that
    // outlives setup (setup_pool is destroyed after scene construction).
    device_ = device.handle();
    {
        VkCommandPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        info.queueFamilyIndex = device.queue_families().graphics;
        vkCreateCommandPool(device_, &info, nullptr, &terrain_pool_);
    }
    terrain_transfer_ = engine::rhi::TransferContext{device_, terrain_pool_,
                                                     device.graphics_queue(),
                                                     device.max_sampler_anisotropy(),
                                                     device.texture_caps()};
    if (auto tp = engine::renderer::TerrainPass::create(device, allocator, pipeline_cache,
                                                        terrain_transfer_, shader_dir);
        tp) {
        terrain_pass_ = std::move(*tp);
    } else {
        std::fprintf(stderr, "[warn] terrain pass create failed: %s\n", tp.error().message.c_str());
    }
    grass_.emplace(device, allocator, pipeline_cache, terrain_transfer_, shader_dir,
                   k_frames_in_flight);
    // The biome pass reads its counts back when its ring returns to a slot:
    // that frame must have finished, i.e. the ring outlasts the frames in flight.
    static_assert(engine::renderer::biome_place_ring > k_frames_in_flight);
    biome_.emplace(device, allocator, pipeline_cache, terrain_transfer_, shader_dir);
    decals_.emplace(device, allocator, pipeline_cache, terrain_transfer_, shader_dir,
                    k_frames_in_flight, project_root, engine_root);
    particles_.emplace(device, allocator, pipeline_cache, terrain_transfer_, shader_dir,
                       project_root, k_frames_in_flight);
    precipitation_.emplace(device, allocator, pipeline_cache, shader_dir, k_frames_in_flight);

    // QUAT_TERRAIN=1: drop a procedural terrain tile under the showcase scene
    // (sunken so its mid heights sit near the platform) — exercises the full
    // async generate -> upload -> chunked LOD draw path without the editor.
    add_env_terrain(scene);
}

void WorldRuntime::start_network(engine::scene::Scene& scene) {
    net_ = engine::net::NetSession::from_environment(scene.registry());
}

void WorldRuntime::init_audio(const std::filesystem::path& asset_root) {
    audio_.emplace(AudioRuntime::create(asset_root));
    if (precipitation_) precipitation_->set_audio(audio_->engine()); // thunder (R13.2)
}

void WorldRuntime::init_scripts(const std::filesystem::path& project_root,
                                engine::script::ScriptServices services) {
    engine::script::ScriptRuntime::Options options;
    options.scripts = engine::script::project_scripts(project_root);
#ifdef ENGINE_EDITOR
    options.watch = true;
#endif
    options.watch = engine::core::env_flag("QUAT_SCRIPT_HOT_RELOAD", options.watch);
    if (const engine::game::ModuleSet* m = modules_.modules(); m != nullptr) {
        options.modules.assign(m->lua_modules().begin(), m->lua_modules().end());
    }
    // Module Lua functions run with the same SystemContext as module systems.
    options.module_call = [this](engine::scene::Scene& scene, std::uint64_t frame,
                                 const engine::script::LuaFunction& fn, const nlohmann::json& args) {
        return modules_.call_lua(fn, scene, simulated_physics(), frame, args);
    };
    services.project_root = project_root;
    script_services_ = std::move(services);
    scripts_.emplace(std::move(options));
    scripts_->set_services(script_services_);
}

void WorldRuntime::fill_remote_targets(RemoteBridgeTargets& targets) {
    targets.terrain_height = [this](float lx, float lz) { return local_ground_height(lx, lz); };
    targets.terrain_streamer = &terrain_streamer_;
    targets.terrain_heightmap = &terrain_heightmap_;
    targets.terrain_anchor = &terrain_anchor_;
    targets.navmesh = &nav_.mesh;
    targets.modules = &modules_;
    targets.scene_replaced = [this](const char* why) { on_scene_replaced(why); };
    targets.demo_physics = &demo_.physics_world;
    targets.scripts = scripts();
#ifdef ENGINE_EDITOR
    targets.play_physics = &play_physics_;
#endif
}

void WorldRuntime::shutdown() {
    // Frames no longer run, so a GPU tile would never be delivered (audit
    // D1): abandon it, and stop a CPU job at its next erosion step, before
    // waiting on the job.
    abandon_terrain_job();
    if (terrain_job_.valid()) terrain_job_.wait(); // worker may still hold the params
    if (terrain_pool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, terrain_pool_, nullptr);
        terrain_pool_ = VK_NULL_HANDLE;
    }
}

void WorldRuntime::abandon_terrain_job() {
    terrain_pass_.abandon_pending_tiles();
    if (terrain_cancel_) terrain_cancel_->store(true);
}

void WorldRuntime::drive_character(engine::scene::Scene& scene, const glm::vec3& wish, float dt) {
    // Offline this sets the controller's move; networked, NetSession
    // predicts it (client) or leaves it to the remote player (host).
    net_.drive_character(scene.registry(),
                         demo_.physics_world ? &*demo_.physics_world : nullptr,
                         demo_.character_entity, wish, dt);
}

void WorldRuntime::simulate(engine::scene::Scene& scene, std::uint64_t frame_number, float dt,
                            float sim_dt, const PlayStep* play) {
    // Spin the demo cube (if present — the editor may have deleted it).
    if (demo_.spin_entity != entt::null) {
        auto* spin_tf =
            scene.registry().valid(demo_.spin_entity)
                ? scene.registry().try_get<engine::scene::Transform>(demo_.spin_entity)
                : nullptr;
        if (spin_tf == nullptr) {
            demo_.spin_entity = entt::null; // deleted in the editor — stop driving it
        } else {
            spin_tf->local =
                glm::translate(glm::mat4(1.0F), demo_.spin_pos) *
                glm::rotate(glm::mat4(1.0F), static_cast<float>(frame_number) * 0.02F,
                            glm::normalize(glm::vec3(0.3F, 1.0F, 0.2F))) *
                glm::scale(glm::mat4(1.0F), glm::vec3(demo_.spin_scale));
        }
    }

    // Networking before the simulation: the host steps the remote player's
    // inputs, a joined client reconciles and applies replicated poses (so
    // this frame's physics and draw list see them).
    {
        QUAT_ZONE_C("net_update", engine::core::ProfileCategory::system);
        net_.update(scene.registry(), demo_.physics_world ? &*demo_.physics_world : nullptr,
                    demo_.character_entity, dt);
    }

    if (scripts_) {
        QUAT_ZONE_N("script_hot_reload");
        scripts_->poll_changes(); // hot reload (G7), once per frame
    }

    // Audit D2: every simulation system advances by the same sim_dt. A scaled
    // dt above the physics budget runs in equal slices (systems in the same
    // order per slice); animation samples the whole sim_dt in the scene tick.
    // A paused frame still runs the systems once with dt 0 (bodies for new
    // entities, swept bodies, kinematic poses).
    //
    // World transforms are resolved before every slice, the first included:
    // the systems read Transform.world (physics creates bodies at it, nav and
    // behaviour trees steer from it), and entities created or edited since
    // the last scene tick — the startup scene on frame 0, a remote spawn, an
    // editor edit — would otherwise be read at a stale or identity world
    // (issue #21: the physics demo's boxes were all created at the origin,
    // inside the floor, and fell out of the world).
    // Nothing simulates in edit mode without a demo physics world: the
    // transform passes and empty slices are skipped (the scene tick below
    // still resolves transforms and animates).
    const bool simulates = demo_.physics_world.has_value() ||
                           (play != nullptr && play_physics_.has_value());
    // Game module systems (G17.1) are gameplay: they run in play.
    using engine::game::Phase;
    const bool run_modules = play != nullptr && modules_.active();
    engine::physics::PhysicsWorld* const physics = simulated_physics();
    if (run_modules) modules_.run(Phase::input, scene, physics, frame_number, sim_dt);
    // The deterministic simulation (G21.0): after input, before the physics
    // slices. Its ticks follow the debug clock (paused with it, scaled by its
    // time scale); the sim's own scheduler turns that time into whole ticks.
    if (play != nullptr) {
        if (auto* sim = engine::scene::find_sim_session(scene.registry())) {
            QUAT_ZONE_C("sim_tick", engine::core::ProfileCategory::system);
            sim->frame(scene.registry(), std::llround(static_cast<double>(sim_dt) * 1.0e6));
        }
    }
    engine::core::SimSlices slices =
        engine::core::slice_sim_dt(sim_dt, engine::physics::PhysicsWorld::max_update_dt);
    if (slices.count == 0) slices = {.count = 1, .dt = 0.0F};
    for (std::uint32_t i = 0; simulates && i < slices.count; ++i) {
        {
            QUAT_ZONE_C("transform_system", engine::core::ProfileCategory::system);
            engine::scene::transform_system(scene.registry());
        }
        if (run_modules) modules_.run(Phase::pre_physics, scene, physics, frame_number, slices.dt);
        simulate_slice(scene, slices.dt, play);
        if (run_modules) modules_.run(Phase::post_physics, scene, physics, frame_number, slices.dt);
    }
    if (run_modules && !simulates) { // no physics this frame: once, on the frame's time
        modules_.run(Phase::pre_physics, scene, physics, frame_number, sim_dt);
        modules_.run(Phase::post_physics, scene, physics, frame_number, sim_dt);
    }
    // Animation state machines (A14.3) are gameplay: in play, after scripts
    // and modules set this frame's parameters, before the scene tick samples
    // the clips they switch to.
    if (play != nullptr) {
        QUAT_ZONE_C("anim_state_machine_system", engine::core::ProfileCategory::system);
        engine::scene::anim_state_machine_system(scene.registry(), sim_dt);
    }
    // Advances any Animators by simulated time; modules' post_transform and
    // pre_render phases run inside it. Splines (G18): world-space curves and
    // ground-draped samples for the edits and transforms resolved above,
    // rebuilt before pre_render so module systems read this frame's caches.
    engine::scene::SceneTickHooks hooks =
        run_modules ? modules_.hooks(scene, physics, frame_number) : engine::scene::SceneTickHooks{};
    // Follow rigs (G15.2) then place their cameras: after physics, character
    // movement, scripts and the transform pass, before anything renders, so
    // the camera never lags the player by a frame. They run on the real
    // frame time (`dt`), like G15.1's rigs: a paused game's camera settles.
    hooks.pre_render = [&scene, this, dt, physics,
                        modules_pre_render = std::move(hooks.pre_render)](float tick_dt) {
        engine::scene::update_spline_caches(scene.registry(), ground_height_at_);
        update_follow_rigs(scene.registry(), physics, scripts_ ? &*scripts_ : nullptr, view_actions_, dt);
        if (modules_pre_render) modules_pre_render(tick_dt);
    };
    scene.tick(sim_dt, foot_probe_, hooks);

    // Replication: the host broadcasts moved entities (fresh world poses).
    QUAT_ZONE_C("net_publish", engine::core::ProfileCategory::system);
    net_.publish(scene.registry(), dt);
}

void WorldRuntime::simulate_slice(engine::scene::Scene& scene, float sim_dt,
                                  const PlayStep* play) {
    using engine::core::ProfileCategory;
    if (demo_.physics_world) {
        if (demo_.character_mode) {
            QUAT_ZONE_C("character_system", ProfileCategory::system);
            engine::scene::character_system(scene.registry(), *demo_.physics_world, sim_dt);
        } else {
            QUAT_ZONE_C("physics_system", ProfileCategory::system);
            if (dynamic_meshes_ != nullptr) {
                engine::scene::dynamic_mesh_collider_system(scene.registry(), *demo_.physics_world,
                                                            *dynamic_meshes_);
            }
            engine::scene::physics_system(scene.registry(), *demo_.physics_world, sim_dt);
            engine::scene::publish_physics_events(*demo_.physics_world,
                                                  engine::core::event_ring());
        }
    } else if (play != nullptr && play_physics_) {
        // Perception: the trees see the user's view — the fly camera,
        // unless Play looks through the scene's active Camera entity
        // (then near_camera falls back to that entity).
        const bool viewing_scene_camera =
            play->use_scene_camera &&
            engine::scene::find_active_camera(scene.registry()) != entt::null;
        {
            QUAT_ZONE_C("bt_system", ProfileCategory::system);
            engine::scene::bt_system(
                scene.registry(), sim_dt,
                {.navmesh = &nav_.mesh,
                 .ground_height = ground_height_at_,
                 .viewer = viewing_scene_camera ? std::nullopt
                                                : std::optional(play->fly_camera_pos)});
        }
        if (std::exchange(nav_.auto_bake, false) && !nav_.mesh.valid() &&
            !scene.registry().view<engine::scene::NavAgent>().empty()) {
            nav_.request = true; // baked below, this frame
            std::fprintf(stderr, "[nav] no navmesh for the agents: baking one\n");
        }
        {
            QUAT_ZONE_C("nav_agent_system", ProfileCategory::system);
            engine::scene::nav_agent_system(scene.registry(), nav_.mesh, sim_dt,
                                            ground_height_at_);
        }
        {
            QUAT_ZONE_C("character_system", ProfileCategory::system);
            engine::scene::character_system(scene.registry(), *play_physics_, sim_dt);
        }
        {
            QUAT_ZONE_C("physics_system", ProfileCategory::system);
            if (dynamic_meshes_ != nullptr) {
                engine::scene::dynamic_mesh_collider_system(scene.registry(), *play_physics_,
                                                            *dynamic_meshes_);
            }
            engine::scene::physics_system(scene.registry(), *play_physics_, sim_dt);
        }
        engine::scene::publish_physics_events(*play_physics_, engine::core::event_ring());
        // Scripts see this step's trigger events, then update (G7); their
        // moves and impulses apply on the next physics step.
        if (scripts_ && scripts_->running()) {
            QUAT_ZONE_C("script_system", ProfileCategory::system);
            scripts_->dispatch_triggers(*play_physics_);
            scripts_->update(sim_dt);
        }
    }
}

void WorldRuntime::update_audio(engine::scene::Scene& scene, const glm::mat4& view, bool live,
                                float dt) {
    if (!audio_) return;
    QUAT_ZONE_C("audio_system", engine::core::ProfileCategory::system);
    audio_->update(scene.registry(), view, live, dt);
}

void WorldRuntime::update_terrain(engine::scene::Scene& scene, const glm::vec3& camera_pos,
                                  float dt) {
    QUAT_ZONE_N("terrain_update");
    // Terrain upkeep: single-tile mode generates async on demand; streaming
    // mode keeps a seamless tile window centred on the camera (12.4). Both
    // upload before this frame's graph builds, without pipeline stalls.
    // The pass's upkeep runs every frame, terrain or not: it frees retired
    // tiles and finished GPU jobs, and stops GPU work nobody wants any more.
    terrain_pass_.tick(dt);
    terrain_anchor_ = glm::vec3(0.0F);
    terrain_snowline_ = 110.0F;
    terrain_present_ = false;
    terrain_hidden_ = false;
    terrain_stream_mode_ = false;
    for (auto&& [te, tcomp] : scene.registry().view<engine::scene::Terrain>().each()) {
        terrain_present_ = true;
        // A hidden Terrain (E8.4b) keeps streaming, physics and navigation;
        // only its draw is skipped (terrain_drawable()).
        terrain_hidden_ = scene.registry().all_of<engine::scene::Hidden>(te);
        terrain_stream_mode_ = tcomp.streaming;
        const auto* tf = scene.registry().try_get<engine::scene::Transform>(te);
        terrain_anchor_ = tf != nullptr ? glm::vec3(tf->world[3]) : glm::vec3(0.0F);
        terrain_snowline_ = tcomp.snowline_m;
        terrain_pass_.set_material(tcomp.material);

        // #67: a configuration over the memory / droplet budget is not
        // generated (the codec rejects it; editor edits bypass the codec).
        // Whatever is loaded stays; a pending regenerate waits for a fix.
        if (const auto over = engine::terrain::terrain_budget_problem(
                tcomp.params, tcomp.streaming, tcomp.stream_radius)) {
            if (over->message != terrain_budget_error_) {
                std::fprintf(stderr, "[terrain] not generating: %s\n", over->message.c_str());
                terrain_budget_error_ = over->message;
            }
            break;
        }
        terrain_budget_error_.clear();

        if (tcomp.streaming) {
            if (tcomp.regenerate || !terrain_streamer_) {
                tcomp.regenerate = false;
                // Tear down whichever mode ran before this configuration.
                if (terrain_streamer_) {
                    for (const auto& [c, m] : terrain_streamer_->maps()) {
                        terrain_pass_.remove_tile(c);
                    }
                }
                terrain_pass_.remove_tile(glm::ivec2(0, 0));
                terrain_streamer_.emplace(tcomp.params, tcomp.stream_radius);
                terrain_streamer_->set_generator( // R10.2 GPU synthesis
                    tcomp.gpu_generate ? terrain_pass_.tile_generator() : nullptr);
                invalidate_navmesh("terrain regenerated");
                std::fprintf(stderr, "[terrain] streaming world (seed %u, radius %d)\n",
                             tcomp.params.seed, tcomp.stream_radius);
            } else {
                // Edits that keep the shape (issue #38): a new radius resizes
                // the window around the tiles already loaded; the generator
                // choice applies to the next tile.
                if (terrain_streamer_->radius() != tcomp.stream_radius) {
                    terrain_streamer_->set_radius(tcomp.stream_radius);
                    std::fprintf(stderr, "[terrain] stream radius %d\n", tcomp.stream_radius);
                }
                terrain_streamer_->set_generator(
                    tcomp.gpu_generate ? terrain_pass_.tile_generator() : nullptr);
            }
        } else {
            if (terrain_streamer_) {
                for (const auto& [c, m] : terrain_streamer_->maps()) {
                    terrain_pass_.remove_tile(c);
                }
                terrain_streamer_.reset();
                tcomp.regenerate = true; // rebuild the fixed tile
            }
            // A regenerate supersedes a job still running (slider drags):
            // cancel it so the new parameters do not queue behind it; the
            // cancelled result arrives invalid and is skipped below.
            if (tcomp.regenerate && terrain_job_.valid() && terrain_cancel_) {
                terrain_cancel_->store(true);
            }
            if (tcomp.regenerate && !terrain_job_.valid()) {
                tcomp.regenerate = false;
                terrain_cancel_ = engine::terrain::make_cancel_token();
                engine::terrain::TileGenerator* backend =
                    tcomp.gpu_generate ? terrain_pass_.tile_generator() : nullptr;
                terrain_job_external_ = backend != nullptr && backend->supports(tcomp.params);
                terrain_job_polls_ = 0;
                terrain_job_ = engine::terrain::generate_tile_async( // R10.2: GPU or CPU
                    backend, tcomp.params, terrain_cancel_);
                std::fprintf(stderr, "[terrain] generating %ux%u tile (seed %u)...\n",
                             tcomp.params.resolution, tcomp.params.resolution,
                             tcomp.params.seed);
            }
        }
        break; // a single Terrain entity drives the world
    }
    if (terrain_present_) sync_terrain_edits(scene);
    if (terrain_streamer_ && terrain_present_ && terrain_stream_mode_) {
        const auto ev = terrain_streamer_->update(
            glm::vec2(camera_pos.x - terrain_anchor_.x, camera_pos.z - terrain_anchor_.z));
        for (const glm::ivec2& c : ev.removed) {
            terrain_pass_.remove_tile(c);
            if (play_physics_ && terrain_bodies_.contains(c)) {
                play_physics_->remove_body(terrain_bodies_.at(c));
                terrain_bodies_.erase(c);
            }
        }
        for (const glm::ivec2& c : ev.ready) {
            engine::terrain::Heightmap& map = *terrain_streamer_->find_map(c);
            prepare_edited_tile(c, map);
            if (auto r = terrain_pass_.set_tile(c, map, terrain_transfer_); r) {
                std::fprintf(stderr, "[terrain] tile (%d,%d) streamed in\n", c.x, c.y);
            } else {
                std::fprintf(stderr, "[terrain] tile upload failed: %s\n",
                             r.error().message.c_str());
            }
            if (play_physics_) {
                const std::uint32_t body = engine::scene::add_height_field_body(
                    *play_physics_, map, terrain_streamer_->tile_origin(c, terrain_anchor_));
                if (body != engine::physics::PhysicsWorld::invalid_body) {
                    terrain_bodies_.emplace(c, body);
                }
            }
        }
    }
    update_terrain_far(scene, camera_pos); // R27.2
    // The Terrain entity went away mid-generation: nothing wants the tile,
    // and a GPU job would not progress without the terrain pass (audit D1).
    if (!terrain_present_ && terrain_job_.valid()) abandon_terrain_job();
    // generate_tile_async hands out a GPU job when it can (R10.2), whose
    // producer only progresses between frames (audit D1): that one keeps the
    // plain poll (a lockstep wait would deadlock the main thread) and lands on
    // a frame-driven schedule. A CPU worker lands in lockstep in a
    // reproducible run (core::async_result_ready, #604).
    const bool terrain_job_ready =
        terrain_job_.valid() &&
        (terrain_job_external_
             ? terrain_job_.wait_for(std::chrono::seconds(0)) == std::future_status::ready
             : engine::core::async_result_ready(terrain_job_, terrain_job_polls_));
    if (terrain_job_ready) {
        engine::terrain::Heightmap map = terrain_job_.get();
        if (!map.valid()) return; // cancelled / abandoned
        terrain_heightmap_ = std::move(map);
        prepare_edited_tile(glm::ivec2(0, 0), terrain_heightmap_);
        invalidate_navmesh("terrain regenerated");
        if (auto r = terrain_pass_.set_tile(glm::ivec2(0, 0), terrain_heightmap_,
                                            terrain_transfer_);
            r) {
            std::fprintf(stderr, "[terrain] tile ready (%.0f m, heights %.1f..%.1f m)\n",
                         terrain_heightmap_.tile_size_m, terrain_heightmap_.min_height,
                         terrain_heightmap_.max_height);
            settle_demo_on_terrain(scene);
        } else {
            std::fprintf(stderr, "[terrain] upload failed: %s\n", r.error().message.c_str());
        }
    }
}

void WorldRuntime::settle_demo_on_terrain(engine::scene::Scene& scene) {
    entt::registry& r = scene.registry();
    if (demo_.root == entt::null || demo_.pedestal == entt::null) return;
    // A replaced scene may have recycled the ids: only the showcase's own
    // pedestal-under-root pair is moved.
    const auto* parent = r.valid(demo_.pedestal) ? r.try_get<engine::scene::Parent>(demo_.pedestal)
                                                 : nullptr;
    if (!r.valid(demo_.root) || parent == nullptr || parent->entity != demo_.root ||
        !r.all_of<engine::scene::Transform>(demo_.root) ||
        !r.all_of<engine::scene::Transform>(demo_.pedestal) || !terrain_heightmap_.valid()) {
        return;
    }
    // Room above the highest ground for the tallest grass blades (0.75 m by
    // default) so none pokes through the plate; the foot is buried a little.
    constexpr float k_clearance = 0.8F;
    constexpr float k_embed = 0.5F;
    auto& root_tf = r.get<engine::scene::Transform>(demo_.root);
    const glm::vec2 centre(root_tf.world[3].x, root_tf.world[3].z);
    const float half = terrain_heightmap_.tile_size_m * 0.5F;
    const engine::scene::GroundLattice lattice{
        glm::vec2(terrain_anchor_.x - half, terrain_anchor_.z - half),
        terrain_heightmap_.metres_per_texel()};
    const auto span =
        engine::scene::ground_span(ground_height_at_, centre, demo_.footprint_half, lattice);
    if (!span) {
        std::fprintf(stderr, "[terrain] showcase plate is off the terrain tile; left in place\n");
        return;
    }
    const engine::scene::Pedestal pedestal = engine::scene::pedestal_on(*span, k_clearance, k_embed);

    // The root is a scene root (no parent): its local is its world.
    const float old_y = root_tf.local[3].y;
    root_tf.local[3].y = pedestal.top_y;
    root_tf.world = root_tf.local;
    // The pedestal box hangs below the root's origin, scaled to the depth.
    const float depth = std::max(pedestal.depth(), 2.0F * k_pedestal_mesh_half_height);
    r.get<engine::scene::Transform>(demo_.pedestal).local =
        glm::translate(glm::mat4(1.0F), glm::vec3(0.0F, -0.5F * depth, 0.0F)) *
        glm::scale(glm::mat4(1.0F),
                   glm::vec3(1.0F, depth / (2.0F * k_pedestal_mesh_half_height), 1.0F));
    engine::scene::transform_system(r);
    demo_shift_ += pedestal.top_y - old_y;
    std::fprintf(stderr,
                 "[terrain] showcase settled on the terrain: plate top %.2f m (ground %.2f..%.2f m "
                 "under it)\n",
                 pedestal.top_y, span->min_y, span->max_y);
}

std::optional<engine::asset::Aabb> WorldRuntime::terrain_view_bounds(const glm::vec3& eye) const {
    if (!terrain_present_) return std::nullopt;
    if (terrain_stream_mode_ && terrain_streamer_) {
        // Heights of the loaded tiles; before any loads, the nominal range.
        const engine::terrain::TerrainParams& base = terrain_streamer_->base();
        float lo = 0.0F;
        float hi = base.height_m;
        if (!terrain_streamer_->maps().empty()) {
            lo = std::numeric_limits<float>::max();
            hi = std::numeric_limits<float>::lowest();
            for (const auto& [coord, map] : terrain_streamer_->maps()) {
                lo = std::min(lo, map.min_height);
                hi = std::max(hi, map.max_height);
            }
        }
        engine::asset::Aabb box = engine::scene::streaming_window_bounds(
            eye, terrain_anchor_, base.tile_size_m, terrain_streamer_->radius(), lo, hi);
        if (terrain_far_reach_ > 0.0F) {
            // R27.2: the far field reaches the horizon. derive_clip_range takes
            // the farthest corner, so a square of half-side reach/sqrt(2) puts
            // the far plane just past the horizon distance.
            const float r = terrain_far_reach_ * 0.70711F;
            box.min = glm::min(box.min, glm::vec3(eye.x - r, box.min.y,
                                                  eye.z - r));
            box.max = glm::max(box.max, glm::vec3(eye.x + r, box.max.y,
                                                  eye.z + r));
        }
        return box;
    }
    if (!terrain_heightmap_.valid()) return std::nullopt;
    const float half = terrain_heightmap_.tile_size_m * 0.5F;
    return engine::asset::Aabb{
        terrain_anchor_ + glm::vec3(-half, terrain_heightmap_.min_height, -half),
        terrain_anchor_ + glm::vec3(half, terrain_heightmap_.max_height, half)};
}

void WorldRuntime::service_navmesh_request(engine::scene::Scene& scene) {
    // Navmesh bake requested from the Physics panel: gather the static
    // walkable geometry (terrain + static box colliders) and run Recast.
    // Blocking, but explicit and logged (editor tooling).
    if (!nav_.request) return;
    nav_.request = false;
    QUAT_ZONE_N("navmesh_bake");
    if (auto built = bake_navmesh(scene.registry(),
                                  terrain_streamer_ ? &*terrain_streamer_ : nullptr,
                                  &terrain_heightmap_, terrain_anchor_);
        built) {
        nav_.mesh = std::move(*built);
        const std::size_t edges = nav_.mesh.debug_edges().size();
        nav_.status = "baked: " + std::to_string(edges) + " edges";
    } else {
        // Never keep the old mesh silently: it no longer matches the scene.
        nav_.mesh = {};
        nav_.status = "bake failed: " + built.error().message;
        std::fprintf(stderr, "[nav] bake failed (navmesh cleared): %s\n",
                     built.error().message.c_str());
    }
}

std::expected<void, engine::core::Error> WorldRuntime::begin_play(engine::scene::Scene& scene) {
    auto world = engine::physics::PhysicsWorld::create();
    if (!world) return std::unexpected(world.error());
    play_physics_ = std::move(*world);
    if (dynamic_meshes_ != nullptr) play_meshes_ = dynamic_meshes_->snapshot(); // restored at Stop
    // Terrain joins the simulation as static Jolt height
    // fields matching the rendered surface (12.3/12.4).
    if (terrain_streamer_) {
        glm::vec3 anchor(0.0F);
        for (auto&& [te2, t2] : scene.registry().view<engine::scene::Terrain>().each()) {
            const auto* tf2 = scene.registry().try_get<engine::scene::Transform>(te2);
            anchor = tf2 != nullptr ? glm::vec3(tf2->world[3]) : glm::vec3(0.0F);
            break;
        }
        for (const auto& [c, m] : terrain_streamer_->maps()) {
            const std::uint32_t body = engine::scene::add_height_field_body(
                *play_physics_, m, terrain_streamer_->tile_origin(c, anchor));
            if (body != engine::physics::PhysicsWorld::invalid_body) {
                terrain_bodies_.emplace(c, body);
            }
        }
        std::fprintf(stderr, "[terrain] %zu height-field bodies added\n", terrain_bodies_.size());
    } else if (terrain_heightmap_.valid()) {
        terrain_body_ =
            engine::scene::add_terrain_body(scene.registry(), *play_physics_, terrain_heightmap_);
        if (terrain_body_ != engine::physics::PhysicsWorld::invalid_body) {
            std::fprintf(stderr, "[terrain] height-field body added\n");
        }
    }
    nav_.auto_bake = true; // bake now if agents have no mesh
    // A scene with a sim_world component runs the deterministic simulation.
    if (engine::scene::start_sim_if_configured(scene.registry())) {
        const auto* sim = engine::scene::find_sim_session(scene.registry());
        std::fprintf(stderr, "[sim] simulation started (seed %llu, %u Hz)\n",
                     static_cast<unsigned long long>(sim->settings().seed), sim->world().tick_hz());
    }
    if (scripts_) {
        engine::script::ScriptServices services = script_services_;
        services.physics = &*play_physics_;
        services.dynamic_meshes = dynamic_meshes_;
        scripts_->set_services(std::move(services));
        if (auto started = scripts_->start(scene); !started) {
            std::fprintf(stderr, "[script][warn] scripts disabled: %s\n",
                         started.error().message.c_str());
        }
    }
    return {};
}

bool WorldRuntime::apply_play(PlayMode& mode, engine::scene::Scene& scene) {
    const bool was_active = mode.active();
    (void)mode.apply(scene, {.begin = [this](engine::scene::Scene& s) { return begin_play(s); },
                             .end =
                                 [this, &scene] {
                                     // The simulation and its mirror entities end with play.
                                     engine::scene::stop_sim_session(scene.registry());
                                     end_play();
                                 }});
    if (mode.active() == was_active) return false;
    reset_particles();
    return true;
}

void WorldRuntime::end_play() {
    if (scripts_) { // before the physics world the scripts point at
        scripts_->stop();
        scripts_->set_services(script_services_);
    }
    play_physics_.reset();
    terrain_bodies_.clear(); // died with the play world
    terrain_body_ = engine::physics::PhysicsWorld::invalid_body;
    // Meshes the session added, changed or removed (scripts, remote) go back
    // to how they were, as the restored components expect.
    if (dynamic_meshes_ != nullptr && play_meshes_) dynamic_meshes_->restore(*play_meshes_);
    play_meshes_.reset();
}

void WorldRuntime::service_rts_map_jobs(engine::scene::Scene& scene, const std::filesystem::path& project_root) {
    entt::registry& registry = scene.registry();
    engine::scene::step_rts_map_jobs(registry);
    auto* jobs = registry.ctx().find<engine::scene::RtsMapJobs>();
    if (jobs == nullptr || !jobs->editor_request) return;
    const engine::scene::RtsMapJobs::EditorRequest request = *jobs->editor_request;
    jobs->editor_request.reset();
    // The same ground the navmesh bake reads (a Terrain entity's tiles) and
    // the baked navmesh, looked at again on every step of the job.
    const engine::scene::RtsMapTerrainProvider provider = [this, &registry] {
        return rts_map_terrain(registry, terrain_streamer_ ? &*terrain_streamer_ : nullptr, &terrain_heightmap_,
                               terrain_anchor_, &nav_.mesh);
    };
    // A check re-reads the settings from the map's own file; a bake uses the defaults.
    auto id = engine::scene::start_rts_map_job(registry, request.kind, request.path, project_root,
                                               engine::scene::RtsMapBakeSettings{}, request.use_navmesh, provider);
    if (!id) {
        jobs->last = {request.path, request.kind, engine::scene::RtsMapJobState::failed, false, id.error().message, false};
        return;
    }
    jobs->editor_job = *id;
}

void WorldRuntime::invalidate_navmesh(const char* why) {
    nav_.auto_bake = true;
    if (!nav_.mesh.valid()) return;
    nav_.mesh = {};
    nav_.status = std::string("cleared: ") + why + " (rebake)";
    std::fprintf(stderr, "[nav] navmesh cleared: %s\n", why);
}

} // namespace quat::app
