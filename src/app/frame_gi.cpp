// FrameRenderer's diffuse global illumination (ROADMAP R15.1, tier 0): the
// radiance cache (a probe volume around the camera) filled by the voxel
// tracer, declared after the light culling and before the lighting pass,
// which reads the cache's indirect diffuse light. The `gi` render settings
// group drives it; off (the default), nothing is recorded.

#include "app/frame_renderer.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "app/precipitation_runtime.hpp"
#include "engine/core/async_lockstep.hpp"
#include "engine/core/profile.hpp"
#include "engine/renderer/gi_lit_boxes.hpp"
#include "engine/renderer/gi_spacing_advice.hpp"
#include "engine/renderer/terrain_pass.hpp"
#include "engine/renderer/voxel_regions.hpp"
#include "engine/scene/bounds.hpp"
#include "engine/scene/instanced_mesh.hpp"
#include "engine/scene/ocean.hpp"
#include "engine/rhi/device.hpp"

namespace quat::app {

namespace {

// Terrain tiles the voxel scene and the far terrain march read at most, and
// how far around the volume they are gathered (the march reaches 600 m).
constexpr std::size_t k_gi_terrain_tiles = 16;
constexpr float       k_gi_terrain_reach_m = 600.0F;

} // namespace

void FrameRenderer::create_gi(engine::rhi::PipelineCache& pipeline_cache,
                              const std::string& shader_dir) {
    auto probes = engine::renderer::ProbeVolume::create(*device_, *allocator_, pipeline_cache,
                                                        shader_dir, k_frames_in_flight);
    if (!probes) {
        std::fprintf(stderr, "[warn] global illumination unavailable: %s\n",
                     probes.error().message.c_str());
        return;
    }
    auto tracer = engine::renderer::VoxelTracer::create(*device_, *allocator_, pipeline_cache,
                                                        shader_dir, k_frames_in_flight);
    if (!tracer) {
        std::fprintf(stderr, "[warn] global illumination unavailable: %s\n",
                     tracer.error().message.c_str());
        return;
    }
    gi_probes_.emplace(std::move(*probes));
    gi_tracer_ = std::move(*tracer);
}

engine::renderer::RadianceCacheView
FrameRenderer::add_gi(engine::rhi::RenderGraph& graph, const FrameInputs& in, const FrameScene& fs,
                      const glm::vec3& camera, const engine::renderer::ClusteredLights& lights,
                      const engine::renderer::IblViewSet& ibl,
                      const engine::renderer::LightingTuning& tuning) {
    const engine::renderer::GiSettings& requested = settings_.gi;
    if (!gi_probes_ || !gi_tracer_ || !requested.enabled) {
        // Keep the probes' history from going stale while off: the next
        // enable restarts them.
        if (gi_probes_) {
            (void)gi_probes_->update(graph, frame_, requested, *gi_tracer_, {}, 0);
        }
        return {};
    }
    QUAT_ZONE_N("frame_gi");
    // The settings the cache runs with: probe_spacing_m 0 (auto, the default)
    // is picked from the free height around the camera; a reproducible run
    // (a fixed frame time) chooses once and never changes (#442).
    const engine::renderer::GiSettings settings = gi_auto_.resolve(
        requested, fs.draws, camera, engine::core::async_lockstep());
    // A manual spacing with fewer than four probe rows between floor and
    // ceiling: say so once per spacing.
    // An auto pick the probe budget made coarser: say so once per spacing.
    if (const auto& st = gi_auto_.status(); st.automatic && st.limited && st.spacing_m != gi_budget_warned_m_) {
        gi_budget_warned_m_ = st.spacing_m;
        std::fprintf(stderr,
                     "[warn] GI auto spacing: this room wants %.2f m probes, but that is more than %llu probes "
                     "per cascade; using %.2f m (render.gi.status shows it as spacing_limited)\n",
                     static_cast<double>(st.wanted_spacing_m),
                     static_cast<unsigned long long>(engine::renderer::k_gi_auto_max_probes),
                     static_cast<double>(st.spacing_m));
    }
    if (!gi_auto_.status().automatic) {
        if (const auto warning = gi_spacing_.check(fs.draws, camera, settings.spacing_m())) {
            std::fprintf(stderr, "[warn] %s\n", warning->c_str());
        }
    }
    const engine::renderer::ProbeCascade& cascade = gi_probes_->place(settings, camera);

    // The voxel scene: the frame's opaque entity draws (unculled; the
    // signature skips the re-voxelisation while nothing changed) and the
    // terrain tiles around the volume.
    // The coarsest level's voxel volume (the widest) bounds what is gathered.
    const engine::renderer::VoxelVolume v = engine::renderer::voxel_volume_for(
        cascade.levels[static_cast<std::size_t>(cascade.count - 1)]);
    const glm::vec3 half = glm::vec3(v.dims) * (0.5F * v.voxel_size);
    const glm::vec3 centre = v.min_corner() + half;
    engine::renderer::InstancedDrawList draws = engine::renderer::batch_draws(fs.draws);
    if (in.registry != nullptr) {
        // InstancedMesh placements culled against that volume, grown so the
        // placements a scroll takes in or lets go change no voxel it kept
        // (the camera's list is frustum-culled: what is behind the camera
        // still bounces).
        (void)engine::scene::append_instanced_draws(*in.registry,
                                                    engine::renderer::voxel_gather_cull(v),
                                                    engine::scene::InstancedPass::opaque, draws);
    }
    engine::renderer::VoxelSceneInputs scene;
    scene.draws = &draws;
    std::vector<engine::renderer::TerrainHeightTile> tiles;
    if (in.terrain != nullptr) {
        tiles = in.terrain->height_tiles(glm::vec2(centre.x, centre.z),
                                         std::sqrt(half.x * half.x + half.z * half.z) +
                                             k_gi_terrain_reach_m,
                                         in.terrain_anchor, k_gi_terrain_tiles);
        scene.terrain = tiles;
    }
    if (auto r = gi_tracer_->prepare(graph, frame_, cascade, scene); !r) {
        std::fprintf(stderr, "[warn] gi voxel scene: %s\n", r.error().message.c_str());
        return {};
    }

    // The light the lighting pass shades with, for the probes' ray hits.
    engine::renderer::GiLighting light;
    light.sun_to = glm::normalize(glm::vec3(fs.light.direction));
    light.sun_radiance = glm::vec3(fs.light.color) * fs.light.color.w;
    light.ambient = glm::vec3(fs.light.ambient);
    light.ibl_intensity = tuning.ibl_intensity;
    light.ibl = ibl;
    const bool atmosphere = atmosphere_ && atmosphere_->skyview_view() != VK_NULL_HANDLE &&
                            atmosphere_->transmittance_view() != VK_NULL_HANDLE;
    light.sky_mode = tuning.environment != VK_NULL_HANDLE ? 3 : atmosphere ? 2 : 1;
    light.transmittance = atmosphere ? atmosphere_->transmittance_view() : VK_NULL_HANDLE;
    light.lights = lights;
    // What the frame shades from the cache that the voxel scene does not hold
    // (#572, #598): the blended and transmissive draws (they would block the
    // probes' light), the ocean's surface band (not a draw) and the
    // precipitation volume. The probes within a spacing of one stay active,
    // so they light from the cache. One very large box (the ocean's, the
    // rain's) keeps every probe in it on: a ray cost, not a visual one.
    std::vector<engine::renderer::GiLitBox> candidates;
    for (const engine::renderer::DrawItem& item : fs.transparent_draws) {
        if (item.mesh == nullptr && !item.bounds) continue;
        const engine::asset::Aabb local = item.bounds ? *item.bounds : item.mesh->bounds;
        const engine::asset::Aabb world = engine::scene::transform_bounds(local, item.model);
        candidates.push_back({world.min, world.max});
    }
    if (fs.ocean) {
        candidates.push_back(engine::renderer::ocean_lit_box(
            fs.ocean->sea_level, engine::scene::ocean_wave_extent_m(*fs.ocean), centre - half,
            centre + half));
    }
    if (in.precipitation != nullptr) {
        if (const engine::renderer::PrecipitationFrame* rain = in.precipitation->frame()) {
            const auto boxes = engine::renderer::precipitation_lit_boxes(*rain);
            candidates.insert(candidates.end(), boxes.begin(), boxes.end());
        }
    }
    // The cache takes gi_max_lit_boxes: keep the nearest the camera (the
    // transparents are sorted far to near, so the first ones are the farthest).
    bool truncated = false;
    const std::vector<engine::renderer::GiLitBox> lit_boxes = engine::renderer::nearest_lit_boxes(
        candidates, camera, engine::renderer::gi_max_lit_boxes, &truncated);
    if (truncated && !gi_boxes_warned_) {
        gi_boxes_warned_ = true;
        std::fprintf(stderr,
                     "[warn] gi: %zu blended, ocean and precipitation boxes this frame, the cache "
                     "takes %zu: the ones nearest the camera are kept\n",
                     candidates.size(), engine::renderer::gi_max_lit_boxes);
    }
    auto view = gi_probes_->update(graph, frame_, settings, *gi_tracer_, light,
                                   static_cast<std::uint32_t>(fs.frame_number), gi_reset_,
                                   lit_boxes);
    gi_reset_ = false;
    if (!view) {
        std::fprintf(stderr, "[warn] gi probe volume: %s\n", view.error().message.c_str());
        return {};
    }
    return *view;
}

} // namespace quat::app
