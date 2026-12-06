// FrameRenderer, per frame: gathers the ticked scene into draw lists and builds
// the render graph. Pass order (graph declaration order):
//   sky-view LUT update, HDRI bake or dynamic IBL step, wind field, GBuffer,
//   terrain, grass, decals, wet surfaces, background velocity, Hi-Z, cascaded
//   shadows (GPU fit + cascades), GTAO, screen-space reflections, light
//   culling, cloud shadow
//   map, lighting, volumetrics (aerial perspective, clouds, fog), transparent,
//   particles, reflection colour copy (all at
//   the render extent), upscaler (render -> display extent), depth of field,
//   motion blur (R20, frame_post.cpp), bloom, exposure, tonemap / grade,
//   present copy, editor UI; GPU morphing and skinning are recorded before
//   the graph executes (frame_deform.cpp).

#include "app/frame_renderer.hpp"
#include "app/frame_deform.hpp"
#include "app/decal_runtime.hpp"
#include "app/biome_runtime.hpp"
#include "app/grass_runtime.hpp"
#include "app/particle_runtime.hpp"
#include "app/precipitation_runtime.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/core/profile.hpp"
#include "engine/renderer/photometry.hpp"
#include "engine/renderer/ibl_pass.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/present_target.hpp"
#include "engine/scene/dynamic_mesh_gpu.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/instanced_mesh.hpp"
#include "engine/scene/scene.hpp"
#include "engine/scene/material_override.hpp"
#include "engine/scene/sun_source.hpp"
#include "engine/renderer/weather_surfaces.hpp"
#include "engine/scene/weather_frame.hpp"

namespace quat::app {
namespace {

// R14.1: terrain tiles within this of the camera shape the puddles (beyond,
// a puddle is a few pixels); their shape fades into the noise field toward
// the edge of the nearest tiles' reach (puddle_terrain_reach).
constexpr float k_puddle_tile_radius_m = 2000.0F;

#ifdef ENGINE_EDITOR
// (Re)creates the slot's offscreen viewport image at `extent`. Safe to replace
// here: the slot's fence was waited before its frame is rebuilt. The image is
// in the LDR (UNORM) format: TAA copies the tonemapped, already sRGB-encoded
// bytes into it as into the swapchain, and the UI samples those bytes
// undecoded and blends them in gamma space (issue #92), so the Viewport panel
// shows exactly the bytes the game view presents.
bool ensure_viewport_target(DeferredFrame& frame, const engine::rhi::Device& device,
                            engine::rhi::GpuAllocator& allocator, VkFormat format,
                            VkExtent2D extent) {
    if (frame.viewport_image.handle() != VK_NULL_HANDLE &&
        frame.viewport_extent.width == extent.width &&
        frame.viewport_extent.height == extent.height) {
        return true;
    }
    // TRANSFER_SRC: remote screenshots copy the scene view out of it.
    auto image = allocator.create_image(format, extent,
                                        VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                            VK_IMAGE_USAGE_SAMPLED_BIT);
    if (!image) return false;
    auto view = engine::rhi::create_image_view(device.handle(), image->handle(), format);
    if (!view) return false;
    frame.viewport_image = std::move(*image);
    frame.viewport_view = std::move(*view);
    frame.viewport_extent = extent;
    return true;
}
#endif

} // namespace

engine::renderer::CloudSettings FrameRenderer::current_clouds() const {
    return engine::scene::frame_clouds(settings_.clouds, cloud_time_s_,
                                       has_weather_ ? &weather_ : nullptr, cloud_drift_km_,
                                       camera_pos_);
}

void FrameRenderer::advance_time(float dt) {
    cloud_time_s_ += dt;
    material_time_s_ += static_cast<double>(dt);
    for (DeferredFrame& frame : frames_) {
        frame.mesh.set_material_time(static_cast<float>(material_time_s_));
    }
    if (has_weather_) {
        cloud_drift_km_ += engine::scene::cloud_wind(weather_, settings_.clouds) * (dt * 0.001F);
    }
}

engine::renderer::CsmSettings FrameRenderer::current_csm() const {
    return settings_.shadows.sanitized();
}

engine::renderer::GtaoSettings FrameRenderer::current_gtao() const {
    return settings_.ao.sanitized();
}

engine::renderer::ContactShadowSettings FrameRenderer::current_contact_shadows() const {
    return settings_.contact_shadows.sanitized();
}

FrameScene FrameRenderer::gather(engine::scene::Scene& scene,
                                 const engine::scene::CameraMatrices& cam,
                                 VkExtent2D draw_extent, std::uint64_t frame_number) {
    QUAT_ZONE_N("scene_gather");
    const VkDevice vk_device = device_->handle();
    engine::rhi::GpuAllocator& allocator = *allocator_;
    DeferredFrame& fr = frames_[frame_];
    FrameScene out;

    // R11: render extent, jitter, view motion, camera-cut flag (frame_temporal.cpp).
    begin_view(out, cam, draw_extent, frame_number);

    // The sun's one owner — the HDRI's own sun (R21), the world clock's light
    // or the scene's — decided as environment.get reports it (#121).
    engine::renderer::DirectionalLightParams& light = out.light;
    const engine::scene::SceneSun sun =
        engine::scene::resolve_sun(scene.registry(), settings_.environment, hdri_sun());
    if (sun.light) {
        light.direction = glm::vec4(-glm::normalize(sun.light->direction), 0.0F);
        light.color = glm::vec4(sun.light->color, sun.light->intensity);
        out.sun_illumination.elevation_deg =
            glm::degrees(std::asin(std::clamp(light.direction.y, -1.0F, 1.0F)));
        out.sun_illumination.intensity_units = sun.light->intensity;
        // As lighting.slang: the atmosphere attenuates the sun and draws the
        // sky unless an HDRI environment does.
        out.sun_illumination.through_atmosphere = atmosphere_.has_value() && !hdri_active();
    }

    // Gather point lights from the ECS (world position from Transform); the
    // light-cull compute pass bins them into view clusters on the GPU.
    // Hidden (own or inherited, E8.4b) lights do not light the scene.
    for (auto [e, t, pl] :
         scene.registry()
             .view<const engine::scene::Transform, const engine::scene::PointLight>(
                 entt::exclude<engine::scene::Hidden>)
             .each()) {
        out.point_lights.push_back(engine::renderer::make_point_light(
            glm::vec3(t.world[3]), pl.radius, pl.color,
            engine::renderer::photometry::point_light_units(pl.lumens)));
    }

    // Build the draw list, collecting per-entity deformation work: a morphed
    // or skinned entity uploads its weights / joint matrices into this frame
    // slot's buffers and gets a MorphDispatch / SkinDispatch; its draw points
    // at the deformed output buffer.
    const DeformContext deform{vk_device, &allocator, &temporal_.motion(), frame_number};
    std::vector<engine::renderer::DrawItem>& draws = out.draws;
    std::vector<engine::renderer::DrawItem>& transparent_draws = out.transparent_draws;
    // Hidden (own or inherited, E8.4b) entities draw in no pass: colour, the
    // shadow casters below and the pick buffer all derive from these lists.
    for (auto [e, t, mr] :
         scene.registry()
             .view<engine::scene::Transform, engine::scene::MeshRenderer>(
                 entt::exclude<engine::scene::Hidden>)
             .each()) {
        engine::renderer::DrawItem item;
        item.mesh = mr.mesh.valid() ? &*mr.mesh : nullptr;
        item.material = material_overrides_.drawn(scene.registry(), e, mr);
        item.model = t.world;
        const auto key = static_cast<std::uint64_t>(entt::to_integral(e));
        item.prev_model = temporal_.motion().advance(key, t.world);
        item.pick.object = entt::to_integral(e); // render.pick reports the entity

        // Morph targets, then skinning (#302): the item draws the deformed
        // vertices the compute passes write before the graph runs.
        deform_draw(fr, scene.registry(), e, key, deform, item, out);
        engine::renderer::apply_foliage_wind(item, settings_.foliage); // R14.2
        // Route alpha-blended + transmissive (glass) materials to the forward pass.
        const bool is_transparent =
            item.material != nullptr &&
            (item.material->params.flags &
             (engine::asset::material_blend | engine::asset::material_transmission)) != 0;
        (is_transparent ? transparent_draws : draws).push_back(item);
    }

    prune_deform_buffers(fr, frame_number);

    // R9.2: blended / transmissive InstancedMesh parts, one item per instance.
    engine::scene::append_instanced_transparent_items(scene.registry(), cam.view_proj,
                                                      transparent_draws);
    // Sort transparent draws back-to-front (farthest from the camera first).
    std::sort(transparent_draws.begin(), transparent_draws.end(),
              [&](const engine::renderer::DrawItem& a, const engine::renderer::DrawItem& b) {
                  const float da = glm::distance(glm::vec3(a.model[3]), cam.position);
                  const float db = glm::distance(glm::vec3(b.model[3]), cam.position);
                  return da > db;
              });

    // Shadow casters: everything drawn. The shadow pass routes them by
    // material — opaque and alpha-tested (MASK) casters into the depth
    // cascades, transmissive (glass) and alpha-blended ones into the
    // translucency map, so they cast tinted / partial shadows (R12.11).
    out.shadow_draws = draws;
    out.shadow_draws.insert(out.shadow_draws.end(), transparent_draws.begin(),
                            transparent_draws.end());

    // Sun shadows: cascades are fitted to the unjittered camera (on the GPU,
    // from this frame's depth bounds); casters are culled against the volume
    // every possible cascade fits in.
    out.csm_view = {cam.view, cam.projection, glm::vec3(light.direction)};
    out.shadow_cull_view_proj = engine::renderer::caster_cull_view_proj(
        out.csm_view, current_csm(), engine::renderer::shadow_map_size);
    out.frame_number = frame_number;

    // R13.1: the weather this frame renders.
    out.has_weather = engine::scene::frame_weather(scene.registry(), out.weather);
    // R22.1: the world clock's sky (stars, Moon, the night ground).
    for (const entt::entity e : scene.registry().view<const engine::astro::SkyState>()) {
        out.sky = scene.registry().get<const engine::astro::SkyState>(e);
        break;
    }
    weather_ = out.weather;
    has_weather_ = out.has_weather;
    // R25.2: the season seasonal materials and grass draw with.
    out.season = engine::scene::frame_season(scene.registry());
    // R16.1: the scene's ocean (its sea state resolved against the weather).
    if (settings_.ocean.enabled) out.ocean = engine::scene::frame_ocean(scene.registry());
    camera_pos_ = cam.position;
    return out;
}

bool FrameRenderer::record(const FrameInputs& in) {
    QUAT_ZONE_N("record_frame");
    const engine::rhi::Device& device = *device_;
    engine::rhi::GpuAllocator& allocator = *allocator_;
    engine::rhi::PresentTarget& swapchain = *present_target_; // window or offscreen
    const FrameScene& fs = *in.scene;
    const engine::scene::CameraMatrices& cam = *in.cam;
    const VkExtent2D draw_extent = in.draw_extent;
    const VkExtent2D present_extent = swapchain.extent();
    const VkCommandBuffer cmd = command_buffers_[frame_];
    const std::uint32_t image_index = image_index_;
    DeferredFrame& fr = frames_[frame_];
    draw_extent_ = draw_extent;
    // R11: the scene renders at render_extent; the upscaler resolves to
    // draw_extent, where post-processing and the UI run.
    const VkExtent2D render_extent = fs.render_extent;
    render_extent_ = render_extent;
    apply_texture_lod_bias(fr, render_extent, draw_extent);
    // R22.2.1: every light this frame writes into the HDR is pre-exposed.
    // SSR reads the previous frame's HDR, pre-exposed with the previous value.
    previous_pre_exposure_ = pre_exposure_;
    pre_exposure_ = choose_pre_exposure(in, fr);
    const auto atmos_skyview = [&]() {
        return atmosphere_ ? atmosphere_->skyview_view() : VK_NULL_HANDLE;
    };
    const auto atmos_transmittance = [&]() {
        return atmosphere_ ? atmosphere_->transmittance_view() : VK_NULL_HANDLE;
    };

    engine::rhi::RenderGraph graph(fr.pool);

    // Sky + environment upkeep, declared FIRST so their trailing barriers
    // precede every consumer this frame (the graph keeps declaration order
    // for independent passes). The sky-view LUT recomputes in-graph when
    // the sun moved (no pipeline stall on sun drags); the environment maps
    // are the HDRI's (baked when its inputs change) or the dynamic IBL
    // probe's (one step per frame, flipping when a cycle completes).
    const glm::vec3 sun_to = glm::vec3(fs.light.direction);
    if (atmosphere_) {
        // R27.4: the LUTs follow the `atmosphere` settings and the sky view
        // the camera's altitude.
        const engine::renderer::AtmosphereView atmos_view{
            engine::renderer::make_atmosphere_medium(settings_.atmosphere),
            engine::renderer::atmosphere_camera_radius_km(settings_.atmosphere, cam.position.y)};
        if (auto r = atmosphere_->add_skyview_update_to_graph(graph, sun_to, sky_lights(fs),
                                                                atmos_view); !r) {
            std::fprintf(stderr, "[warn] sky-view update: %s\n", r.error().message.c_str());
        }
    }
    // R13.4: this frame's cloud layer (the sky, its shadows and the probe).
    const engine::renderer::CloudSettings clouds = current_clouds();
    if (volumetrics_) {
        volumetrics_->begin_frame(clouds, fs.has_weather, cam.position, sun_to, in.registry);
    }
    const EnvironmentMaps environment = add_environment(graph, sun_to);

    // R23.2: this frame's budget of dynamic-mesh uploads (drawn from the
    // next frame on, once promoted).
    if (auto uploads = engine::scene::record_dynamic_mesh_uploads(dynamic_meshes_, allocator, graph,
                                                                  fs.frame_number);
        !uploads) {
        std::fprintf(stderr, "[warn] %s\n", uploads.error().message.c_str());
    }
    const engine::renderer::IblViewSet ibl_views = environment.ibl;

    // R13.1: with weather, the global wind field around the camera (grass
    // samples it), advanced by simulated time so pausing freezes the wind
    // with the world. Without weather nothing runs: grass keeps its R9.3 sway.
    wind_clock_.advance(fs.weather, in.sim_dt);
    // Last frame's field is evaluated too, so grass motion vectors (R11)
    // carry the gusts sweeping through, not only the flutter.
    engine::renderer::WindFieldOutput wind{};
    // R14.2: foliage bends in the same field, evaluated at each plant's root
    // for this frame and the last (the velocity of a swaying tree).
    engine::renderer::FoliageWindInput foliage_wind{};
    if (fs.has_weather) {
        const engine::weather::WindFieldParams wind_params =
            engine::weather::wind_field_params(fs.weather, wind_clock_);
        if (fr.wind.valid()) {
            if (auto w = fr.wind.add_to_graph(graph, wind_params,
                                              glm::vec2(cam.position.x, cam.position.z),
                                              prev_wind_params_)) {
                wind = *w;
            } else {
                std::fprintf(stderr, "[warn] wind field: %s\n", w.error().message.c_str());
            }
        }
        if (settings_.foliage.enabled) {
            const bool continuous = prev_wind_params_.has_value();
            foliage_wind = engine::renderer::make_foliage_wind_input(
                wind_params, continuous ? *prev_wind_params_ : wind_params, wind_clock_.time_s,
                continuous ? prev_wind_time_s_ : wind_clock_.time_s);
        }
        prev_wind_params_ = wind_params;
        prev_wind_time_s_ = wind_clock_.time_s;
    } else {
        prev_wind_params_.reset(); // weather (re)appearing starts without field motion
    }

    // R16.1: the FFT ocean's simulation (the surface is drawn after the
    // atmospherics composite, below).
    const std::optional<engine::renderer::OceanSimOutput> ocean = add_ocean_simulation(graph, fs);

    // R9.1: draws sharing mesh + material collapse into instanced draws;
    // R9.2: InstancedMesh placements join them, one draw per (mesh,
    // material), culled per instance (shadow casters against the cascades'
    // cull volume). R11: the opaque placements record their previous
    // transforms for the velocity target.
    // R9.4.2: the placements keep stable LOD history slots across frames.
    lod_slots_.begin_frame();
    engine::scene::FrameDrawLists batches = engine::scene::build_frame_draw_lists(
        *in.registry, fs.draws, fs.shadow_draws, cam.view_proj, fs.shadow_cull_view_proj,
        &temporal_.motion(), &lod_slots_, /*pick_owners=*/static_cast<bool>(in.pick),
        &settings_.foliage);
    // R14.4: biome placement on the terrain's tiles around the camera, and
    // the placed jobs' expansion into the draw arena, before the passes that
    // cull and draw them (their draws read the arena, GPU-sourced); keyed
    // for LOD history like the placements above. It runs before
    // terrain->add_to_graph, so it reads the tiles resident before this
    // frame's streaming update: one frame staler, and safe, since a retired
    // tile's images live on for three frames (terrain_pass.cpp).
    if (in.biome != nullptr) {
        in.biome->add_to_graph(graph, *in.registry, cam.position, in.terrain, in.terrain_anchor,
                               settings_.biome, lod_slots_, foliage_wind, settings_.foliage);
        in.biome->append_draws(batches.opaque, batches.shadow);
    }
    const engine::renderer::InstancedDrawList& shadow_batches = batches.shadow;
    const engine::renderer::InstancedDrawList& opaque_batches = batches.opaque;
    const engine::renderer::RenderSettings& settings = settings_;
    // Hashed alpha (R26.3): the temporal resolve integrates the dither of
    // MASK materials into smooth coverage; the shadow casters match it.
    fr.mesh.set_alpha_hash(settings.taa.enabled, fs.frame_number);
    fr.shadow.set_alpha_hash(settings.taa.enabled);
    // One dither sequence for the GBuffer crossfade and the cascades' caster
    // fade, stepped by the app's frame (not per frame slot).
    const auto dither_frame = static_cast<std::uint32_t>(fs.frame_number);
    fr.mesh.set_lod(settings.lod, lod_slots_.capacity(), dither_frame);
    fr.shadow.set_lod(settings.lod, lod_slots_.capacity(),
                      static_cast<float>(render_extent.height), dither_frame);
    const std::optional<float> season_phase =
        fs.season ? std::optional<float>(fs.season->year_phase) : std::nullopt;
    fr.mesh.set_season_phase(season_phase);
    fr.shadow.set_season_phase(season_phase);
    fr.mesh.set_foliage_wind(foliage_wind);
    fr.shadow.set_foliage_wind(foliage_wind);
    // R28: parallax relief (the GBuffer and the casters agree on it), which
    // self-shadows toward the sun the scene is lit by.
    fr.mesh.set_relief(settings.parallax.enabled);
    fr.shadow.set_relief(settings.parallax.enabled);
    fr.mesh.set_sun(fs.light.color.w > 0.0F
                        ? std::optional<glm::vec3>(glm::vec3(fs.light.direction))
                        : std::nullopt);
    auto gbuffer = fr.mesh.add_to_graph(graph, render_extent, fs.jittered_vp, opaque_batches,
                                        fs.motion);
    if (!gbuffer) {
        std::fprintf(stderr, "[fatal] gbuffer pass: %s\n", gbuffer.error().message.c_str());
        return false;
    }
    if (in.terrain != nullptr) {
        // R27.2: the terrain selects its shadow casters (camera LOD, caster
        // volume) with its own patches; the cascades draw them below.
        const float fov_y = 2.0F * std::atan(1.0F / std::max(std::abs(cam.projection[1][1]), 1e-6F));
        in.terrain->add_to_graph(graph, *gbuffer, render_extent, fs.jittered_vp, cam.position,
                                 in.terrain_anchor, in.terrain_snowline, fov_y,
                                 current_csm().enabled ? &fs.shadow_cull_view_proj : nullptr);
    }
    // render.pick (#333): the frame's opaque surfaces again, into the picked
    // pixel only (pick_readback.hpp), through the unjittered view.
    failed_picks_[frame_].reset();
    if (in.pick && !picks_[frame_].add_to_graph(graph, *allocator_, *in.pick, render_extent,
                                                 cam.view_proj, cam.position, opaque_batches,
                                                 fr.mesh, in.terrain,
                                                 in.biome != nullptr ? in.biome->pick_table() : GpuPickTable{})) {
        failed_picks_[frame_] = in.pick->ticket;
    }
    // R13.2: the rain-occlusion map (covered ground stays dry), puddle
    // ripples and the lightning flash (precipitation_runtime.cpp). Before
    // the grass, which keeps its blades where covered ground holds no water
    // (R14.1), and GTAO, which reads the map to skip occluders buried in
    // lying snow.
    const engine::renderer::WeatherSurfaces surfaces = engine::renderer::WeatherSurfaces::from(
        fs.weather,
        in.terrain != nullptr ? in.terrain_snowline : engine::renderer::k_no_snowline_m);
    engine::renderer::PrecipitationLighting precipitation{};
    if (in.precipitation != nullptr) {
        precipitation = in.precipitation->prepare(
            graph, {.slot = frame_, .registry = in.registry, .cam = &cam,
                    .jittered_proj = fs.jittered_vp * glm::inverse(cam.view),
                    .extent = render_extent, .weather = fs.has_weather ? &fs.weather : nullptr,
                    .settings = settings.precipitation, .cloud_bottom_km = clouds.bottom_km,
                    .sun = fs.light, .wind = wind, .casters = fs.shadow_draws,
                    .terrain = in.terrain, .terrain_anchor = in.terrain_anchor,
                    .sim_dt = in.sim_dt, .dt = in.dt, .pre_exposure = pre_exposure_});
    }
    if (in.grass != nullptr) {
        // R14.1 (#255): blades give way where the lighting draws puddles.
        const quat::app::GrassWater water{.puddle_level = surfaces.puddle_level(),
                                          .rain_occlusion = precipitation.occlusion,
                                          .rain_frame = precipitation.frame};
        in.grass->add_to_graph(graph, frame_, *in.registry, *gbuffer, render_extent,
                               fs.jittered_vp, cam, in.terrain, in.terrain_anchor, in.sim_dt,
                               wind, water);
    }
    // R24.1: deferred decals into the GBuffer, after every opaque writer and
    // before the wet surfaces (a decal on wet ground gets wet with it),
    // GTAO, SSR and the lighting.
    if (in.decals != nullptr) {
        in.decals->add_to_graph(graph, frame_, *in.registry, *gbuffer, render_extent,
                                fs.jittered_vp, fs.jittered_inv_vp, cam.position);
    }
    // R14.1: wet ground into the GBuffer, after every opaque writer and
    // before GTAO and the screen-space reflections, so they and the lighting
    // see the puddles' still water. On the terrain tiles nearest the camera
    // the water collects in hollows and drainage lines, judged on the same
    // tiles and normals as the grass above.
    engine::rhi::ResourceHandle standing_water{};
    if (fr.weather_gbuffer.valid() && surfaces.wetness > 0.0F) {
        std::vector<engine::renderer::TerrainHeightTile> puddle_tiles;
        const glm::vec2 centre(cam.position.x, cam.position.z);
        if (in.terrain != nullptr && surfaces.puddle_level() > 0.0F) {
            // One more than is bound: the nearest tile left out bounds the reach.
            puddle_tiles = in.terrain->height_tiles(centre, k_puddle_tile_radius_m,
                                                    in.terrain_anchor,
                                                    engine::renderer::k_weather_terrain_tiles + 1);
        }
        engine::renderer::WeatherGBufferInputs wet{
            .weather = surfaces,
            .precipitation = precipitation,
            .terrain = puddle_tiles,
            .terrain_reach = engine::renderer::puddle_terrain_reach(puddle_tiles, centre,
                                                                    k_puddle_tile_radius_m),
            .inv_view_proj = fs.jittered_inv_vp,
            .camera_pos = cam.position,
            .extent = render_extent};
        if (auto w = fr.weather_gbuffer.add_to_graph(graph, *gbuffer, wet)) {
            standing_water = *w;
        } else {
            std::fprintf(stderr, "[warn] weather gbuffer pass: %s\n", w.error().message.c_str());
        }
    }
    // R11: camera-only velocity where no geometry was drawn (after every
    // opaque writer).
    velocity_.add_background_to_graph(graph, *gbuffer, render_extent, cam.view_proj);
    // R12: Hi-Z pyramid of the final depth (after terrain / grass), then the
    // sun's cascades fitted to its depth bounds and rendered (shadows.enabled
    // off: no shadow passes, the lighting is unshadowed).
    const engine::renderer::CsmSettings csm = current_csm();
    // A5 debug.stats + the editor's Stats panel: draws after batching (the
    // shadow casters only when the cascades are rendered).
    draw_count_ = engine::scene::frame_draw_count(batches, fs.transparent_draws.size()) -
                  (csm.enabled ? 0 : shadow_batches.draws.size());
    plot_frame_counters(engine::scene::frame_draw_stats(batches, fs.transparent_draws, csm.enabled));
    engine::renderer::HiZTargets hiz{};
    if (fr.hiz.valid()) {
        if (auto h = fr.hiz.add_to_graph(graph, gbuffer->depth, render_extent)) {
            hiz = *h;
        } else {
            std::fprintf(stderr, "[warn] hi-z pass: %s\n", h.error().message.c_str());
        }
    }
    std::vector<engine::renderer::ShadowCaster> extra_casters;
    if (in.terrain != nullptr && csm.enabled) {
        if (auto fn = in.terrain->shadow_casters(fs.shadow_cull_view_proj, cam.position,
                                                 in.terrain_anchor)) {
            extra_casters.push_back(std::move(fn));
        }
    }
    auto shadows = fr.shadow.add_to_graph(graph, fs.csm_view, csm, hiz.valid() ? &hiz : nullptr,
                                          shadow_batches, extra_casters);
    if (!shadows) {
        std::fprintf(stderr, "[fatal] shadow pass: %s\n", shadows.error().message.c_str());
        return false;
    }
    engine::renderer::LightingOcclusion occlusion;
    occlusion.shadows = *shadows;
    occlusion.csm = csm;
    occlusion.gtao = current_gtao();
    if (hiz.valid() && fr.gtao.valid()) {
        const engine::renderer::GtaoSnowCover snow{precipitation.occlusion, precipitation.frame,
                                                   surfaces.snow};
        if (auto ao = fr.gtao.add_to_graph(graph, hiz, gbuffer->normal, render_extent, cam.view,
                                           cam.projection, occlusion.gtao,
                                           static_cast<std::uint32_t>(fs.frame_number), snow)) {
            occlusion.ao = *ao;
        } else {
            std::fprintf(stderr, "[warn] gtao pass: %s\n", ao.error().message.c_str());
        }
    }
    // R21: screen-space reflections over the environment (Hi-Z traced).
    const engine::rhi::ResourceHandle reflections =
        hiz.valid() ? add_reflections(graph, fs, *gbuffer, hiz, cam.position)
                    : engine::rhi::ResourceHandle{};
    occlusion.contact = current_contact_shadows();
    occlusion.projection = cam.projection;
    occlusion.frame_index = static_cast<std::uint32_t>(fs.frame_number);
    // Clustered light culling (R10.1). A camera the clusters cannot
    // represent (non-perspective / no finite far plane) renders unlit by
    // point lights rather than stopping the frame loop.
    engine::renderer::ClusteredLights clustered{};
    if (auto c = fr.light_cull.add_to_graph(graph, cam.view, cam.projection, fs.point_lights)) {
        clustered = *c;
    } else {
        std::fprintf(stderr, "[warn] light cull: %s\n", c.error().message.c_str());
    }
    // R13.1: with weather, the cloud shadow map (one compute pass; the
    // lighting pass samples it). Needs the atmosphere's cloud layer.
    engine::renderer::CloudShadowMap cloud_shadow{};
    if (fs.has_weather && atmosphere_ && volumetrics_ && clouds.enabled && clouds.shadows &&
        fr.cloud_shadow.valid()) {
        if (auto m = fr.cloud_shadow.add_to_graph(graph, sun_to, cam.position,
                                                  volumetrics_->cloud_layer(),
                                                  volumetrics_->noise())) {
            cloud_shadow = *m;
        } else {
            std::fprintf(stderr, "[warn] cloud shadow map: %s\n", m.error().message.c_str());
        }
    }
    // R21 terms (frame_environment.cpp) plus the R13.1 weather surfaces and
    // cloud shadows.
    engine::renderer::LightingTuning tuning =
        lighting_tuning(reflections, environment.background);
    tuning.weather = surfaces;
    tuning.cloud_shadow = cloud_shadow;
    tuning.precipitation = precipitation;
    tuning.pre_exposure = pre_exposure_;
    tuning.reflection_pre_exposure = previous_pre_exposure_;
    tuning.skyview_radius_km = atmosphere_ ? atmosphere_->skyview_radius_km() : 0.0F;
    tuning.standing_water = standing_water; // R14.1
    // R15.1: indirect diffuse light from the probe volume (frame_gi.cpp).
    tuning.gi = add_gi(graph, in, fs, cam.position, clustered, ibl_views, tuning);
    auto hdr = fr.lighting.add_to_graph(graph, *gbuffer, render_extent, fs.light,
                                        fs.jittered_inv_vp, cam.position, occlusion, clustered,
                                        /*enable_sky=*/true, ibl_views, atmos_skyview(),
                                        atmos_transmittance(), tuning);
    if (!hdr) {
        std::fprintf(stderr, "[fatal] lighting pass: %s\n", hdr.error().message.c_str());
        return false;
    }
    // R22.2.1: the stars over the sky, before anything blends over it (the
    // volumetrics composite below covers them with the clouds).
    add_star_field(graph, in, *gbuffer, *hdr);
    // R13.3 / R13.4: aerial perspective, volumetric clouds and fog over the
    // lit image (frame_volumetrics.cpp), before the transparents.
    add_volumetrics(graph, fs, cam, *gbuffer, *hdr, occlusion.shadows, cloud_shadow, clustered,
                    ibl_views, tuning.gi, in.registry);
    // R16.1: the water over the composited opaque scene (it applies the
    // same media in front), writing depth so what lies behind stays hidden.
    if (ocean) add_ocean_surface(graph, fr, fs, cam, *ocean, *gbuffer, *hdr, ibl_views, tuning.gi);
    // Forward-blend transparent geometry over the lit HDR, depth-tested
    // against the opaque GBuffer depth.
    if (!fs.transparent_draws.empty()) {
        fr.transparent.set_pre_exposure(pre_exposure_);
        // R24.2: the frame's decals binned into the same clusters paint them.
        const engine::renderer::ClusteredDecals decals =
            in.decals != nullptr ? in.decals->add_cluster_cull(graph, frame_, clustered)
                                 : engine::renderer::ClusteredDecals{};
        if (auto r = fr.transparent.add_to_graph(graph, *hdr, gbuffer->depth, render_extent,
                                                 fs.jittered_vp, fs.light, cam.position,
                                                 fs.transparent_draws, ibl_views, clustered,
                                                 settings.ibl.intensity, frame_media(), tuning.gi,
                                                 decals,
                                                 {occlusion.shadows, occlusion.csm,
                                                  occlusion.frame_index});
            !r) {
            std::fprintf(stderr, "[fatal] transparent pass: %s\n", r.error().message.c_str());
            return false;
        }
    }
    // GPU particles (R10.3): simulated on the sim clock, drawn over the lit
    // HDR and the transparent geometry, depth-tested against the GBuffer (at
    // the render extent, before the upscaler resolves them with the rest).
    if (in.particles != nullptr) {
        in.particles->add_to_graph(graph, *in.registry,
                                   {frame_, &*gbuffer, *hdr, &clustered, &cam, fs.jittered_vp,
                                    fs.light, render_extent, in.sim_dt, pre_exposure_,
                                    frame_media(), tuning.gi});
    }
    // R13.2: rain / snow, splashes, far sheets and lightning over the lit
    // HDR, depth-tested against the GBuffer (before the upscaler).
    engine::rhi::ResourceHandle reactive{};
    if (in.precipitation != nullptr) {
        reactive = in.precipitation->draw(graph, {gbuffer->depth, *hdr, clustered, ibl_views,
                                                  tuning.gi});
    }
    // R21: this frame's lit HDR is what next frame's reflections show.
    add_reflection_color(graph, *hdr);
    // R11: temporal resolve / upscale of the pre-tonemap HDR to the display
    // extent (frame_temporal.cpp); post-processing runs on its output.
    auto upscaled = add_upscale(graph, fs, *hdr, *gbuffer, draw_extent, reactive);
    if (!upscaled) {
        std::fprintf(stderr, "[fatal] upscaler: %s\n", upscaled.error().message.c_str());
        return false;
    }
    hdr = *upscaled;
    // R20: depth of field and motion blur on the resolved display image.
    hdr = add_cinematic_post(graph, in, *gbuffer, *hdr);
    // Bloom: blur the bright parts of the HDR and add them back before tonemap.
    if (settings.bloom.enabled) {
        const engine::renderer::BloomParams bloom_params{
            .threshold = settings.bloom.threshold,
            .knee = settings.bloom.knee,
            .intensity = settings.bloom.intensity,
            .radius = settings.bloom.radius};
        if (auto r = fr.bloom.add_to_graph(graph, *hdr, draw_extent, bloom_params); !r) {
            std::fprintf(stderr, "[fatal] bloom pass: %s\n", r.error().message.c_str());
            return false;
        }
    }
    // Auto-exposure: measure the (post-bloom) HDR luminance and adapt over
    // time. It keeps measuring in manual mode, so switching back to auto
    // starts from the current scene instead of a stale value.
    // A camera cut / new scene meters afresh instead of adapting from the
    // previous shot.
    engine::renderer::ExposureMetering metering =
        engine::renderer::ExposureMetering::from(settings.exposure, pre_exposure_);
    // A cut restarts from this frame's metering; so does every frame of a
    // bounded capture, which then shows the settled exposure.
    metering.reset = fs.reset_history || settle_exposure_;
    metering.sun = fs.sun_illumination;
    // #271: the dusk curve reads the ambient light of the medium the sky
    // draws (the `atmosphere` settings), not the default one.
    if (atmosphere_) metering.ambient_table = &atmosphere_->ambient_table();
    if (auto r = fr.exposure.add_to_graph(graph, *hdr, draw_extent, in.dt, metering);
        !r) {
        std::fprintf(stderr, "[fatal] exposure pass: %s\n", r.error().message.c_str());
        return false;
    }
    const engine::rhi::ResourceHandle backbuffer = graph.import_image(
        "swapchain", swapchain.images()[image_index], swapchain.image_views()[image_index],
        swapchain.format(), present_extent, VK_IMAGE_LAYOUT_UNDEFINED,
        swapchain.present_layout(),
        // The first barrier waits on the acquire semaphore's stage, so
        // every first touch (layout transition, the present copy) is ordered
        // after the presentation engine releases the image (audit A3).
        k_acquire_wait_stage, /*available_access=*/0,
        // The final transition to the present layout (PRESENT_SRC for a
        // window, TRANSFER_SRC offscreen) is ordered before the stage the
        // render-finished semaphore is signalled at, which present waits
        // on (issue #9).
        k_present_signal_stage);
    // The UI blends in gamma space through the swapchain's UNORM view when
    // the swapchain is mutable-format (ImGuiPass copies through a UNORM
    // scratch image otherwise).
    if (const auto unorm_views = swapchain.unorm_image_views(); !unorm_views.empty()) {
        graph.set_unorm_view(backbuffer, unorm_views[image_index]);
    }
    // In editor mode the frame resolves into the slot's offscreen viewport
    // image (sampled by the Viewport panel); otherwise straight into the
    // swapchain as before.
    engine::rhi::ResourceHandle scene_target = backbuffer;
#ifdef ENGINE_EDITOR
    engine::rhi::ResourceHandle viewport_handle{};
    if (editor_active_) {
        if (!ensure_viewport_target(fr, device, allocator, ldr_format_, draw_extent)) {
            std::fprintf(stderr, "[fatal] viewport target creation failed\n");
            return false;
        }
        viewport_handle = graph.import_image(
            "viewport", fr.viewport_image.handle(), fr.viewport_view.handle(),
            ldr_format_, draw_extent, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        scene_target = viewport_handle;
    }
#else
    (void)device;
    (void)allocator;
#endif
    // Tonemap to an intermediate LDR image viewed as the UNORM twin of the
    // target format (the shader encodes sRGB itself), then byte-copy it into
    // the target. The image is *stored* in the target's format, so the copy
    // into an sRGB swapchain is same-format: a UNORM -> sRGB copy made
    // MoltenVK cache a view of one CAMetalDrawable in the swapchain image and
    // crash at exit (rhi::add_byte_copy).
    const engine::rhi::ResourceHandle ldr_current = graph.create_transient_image(
        "ldr_current", ldr_format_, draw_extent,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        graph.storage_format(scene_target));
    if (auto r = fr.tonemap.add_to_graph(graph, *hdr, ldr_current, draw_extent,
                                         fr.exposure.exposure_buffer_address(),
                                         settings.exposure, tonemap_look(in, fr));
        !r) {
        std::fprintf(stderr, "[fatal] tonemap pass: %s\n", r.error().message.c_str());
        return false;
    }
    // Debug overlays (#277) over the final image: in the viewport, in
    // non-editor builds and in what screenshots capture.
    if (!in.debug_lines.empty() && in.cam != nullptr) {
        engine::renderer::DebugLineFrame lines_frame;
        lines_frame.view_proj = in.cam->view_proj;
        lines_frame.projection = in.cam->projection;
        lines_frame.output_extent = draw_extent;
        lines_frame.depth_extent = render_extent;
        if (auto r = fr.debug_lines.add_to_graph(graph, ldr_current, gbuffer->depth,
                                                 in.debug_lines, lines_frame);
            !r) {
            std::fprintf(stderr, "[fatal] debug lines: %s\n", r.error().message.c_str());
            return false;
        }
    }
    if (auto r = engine::rhi::add_byte_copy(graph, "present_copy", ldr_current, scene_target,
                                            draw_extent);
        !r) {
        std::fprintf(stderr, "[fatal] %s\n", r.error().message.c_str());
        return false;
    }
#ifdef ENGINE_EDITOR
    // Editor UI: build the dockspace + panels (the Viewport panel samples
    // the offscreen scene image), then draw the UI into the swapchain as
    // the last pass. A null/empty draw list (editor disabled) adds no pass.
    {
        const ImDrawData* ui_draw_data = in.build_ui ? in.build_ui() : nullptr;
        if (auto r = fr.imgui.add_to_graph(graph, backbuffer, present_extent, ui_draw_data,
                                           viewport_handle, /*clear=*/editor_active_);
            !r) {
            std::fprintf(stderr, "[fatal] imgui pass: %s\n", r.error().message.c_str());
            return false;
        }
    }
#endif
    if (auto compiled = graph.compile(); !compiled) {
        std::fprintf(stderr, "[fatal] render graph compile failed: %s\n",
                     compiled.error().message.c_str());
        return false;
    }
    // Morph, then skin (compute) before the graph; each record() adds the
    // barrier that makes its output visible to the next reader (skinning,
    // vertex fetch) so the GBuffer sees the deformed vertices.
    if (!fs.morph_dispatches.empty()) {
        QUAT_ZONE_C("morph", engine::core::ProfileCategory::pass);
        static const engine::core::ProfileNameId morph_zone =
            engine::core::intern_profile_name("morph", engine::core::ProfileCategory::pass);
        const engine::rhi::GpuZoneScope gpu_zone(&gpu_profiler_, cmd, morph_zone, "morph");
        if (auto rs = fr.morph.record(cmd, fs.morph_dispatches); !rs) {
            std::fprintf(stderr, "[fatal] morph pass: %s\n", rs.error().message.c_str());
            return false;
        }
    }
    if (!fs.dispatches.empty()) {
        QUAT_ZONE_C("skinning", engine::core::ProfileCategory::pass);
        static const engine::core::ProfileNameId skinning_zone =
            engine::core::intern_profile_name("skinning", engine::core::ProfileCategory::pass);
        const engine::rhi::GpuZoneScope gpu_zone(&gpu_profiler_, cmd, skinning_zone, "skinning");
        if (auto rs = fr.skinning.record(cmd, fs.dispatches); !rs) {
            std::fprintf(stderr, "[fatal] skinning pass: %s\n", rs.error().message.c_str());
            return false;
        }
    }
    graph.execute(cmd, &gpu_profiler_);
    return true;
}

} // namespace quat::app
