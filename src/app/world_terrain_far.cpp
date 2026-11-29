// WorldRuntime: the far-field terrain of a streamed world (ROADMAP R27.2).
//
// A streamed world draws coarse far-field levels around the camera
// (terrain::FarFieldStreamer, render-only) so the terrain reaches the
// horizon; the near tiles, physics and navigation are untouched. A single
// fixed tile stays a bounded island. The LOD settings (Terrain::lod) go to
// the TerrainPass every frame (cheap when unchanged).

#include <algorithm>
#include <cstdio>
#include <limits>

#include "app/world_runtime.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "engine/terrain/cdlod.hpp"

namespace quat::app {

void WorldRuntime::update_terrain_far(engine::scene::Scene& scene, const glm::vec3& camera_pos) {
    const engine::scene::Terrain* tcomp = nullptr;
    for (auto&& [te, t] : scene.registry().view<engine::scene::Terrain>().each()) {
        tcomp = &t;
        break; // a single Terrain entity drives the world
    }
    const bool wanted = tcomp != nullptr && terrain_present_ && terrain_stream_mode_ &&
                        terrain_streamer_ && tcomp->lod.far_field && tcomp->far_levels > 0;
    engine::terrain::CdlodConfig lod = tcomp != nullptr ? tcomp->lod : engine::terrain::CdlodConfig{};
    if (!wanted) {
        if (terrain_far_) {
            terrain_far_.reset();
            terrain_pass_.clear_far_levels();
            std::fprintf(stderr, "[terrain] far field off\n");
        }
        terrain_far_reach_ = 0.0F;
        lod.far_field = false;
        terrain_pass_.set_lod(lod);
        return;
    }

    // A new world shape or level count starts the far field over.
    const engine::terrain::TerrainParams& base = terrain_streamer_->base();
    if (!terrain_far_ || !engine::terrain::same_shape(terrain_far_params_, base) ||
        terrain_far_level_count_ != tcomp->far_levels) {
        terrain_pass_.clear_far_levels();
        engine::terrain::FarFieldConfig cfg;
        cfg.levels = tcomp->far_levels;
        terrain_far_.emplace(base, cfg, &terrain_far_source_);
        terrain_far_params_ = base;
        terrain_far_level_count_ = tcomp->far_levels;
        std::fprintf(stderr, "[terrain] far field: %u levels of %u^2\n", cfg.levels,
                     cfg.resolution);
    }

    // The eye on the CDLOD lattice (lattice 0 = tile (0,0)'s minimum corner).
    const float q = terrain_far_->quad_m();
    const auto qpt = static_cast<float>(terrain_far_->quads_per_tile());
    const glm::vec2 eye((camera_pos.x - terrain_anchor_.x) / q + 0.5F * qpt,
                        (camera_pos.z - terrain_anchor_.z) / q + 0.5F * qpt);
    for (const std::uint32_t index : terrain_far_->update(eye)) {
        const auto& level = terrain_far_->levels()[index];
        if (auto r = terrain_pass_.set_far_level(index, level, terrain_transfer_); !r) {
            std::fprintf(stderr, "[terrain] far-field level %u: %s\n", index,
                         r.error().message.c_str());
        }
    }

    // The drawn distance: the user's cap, the coarsest level's coverage (the
    // eye is at most an eighth of its extent off its centre) and the
    // geometric horizon from the eye's altitude over the far field's lowest
    // terrain, plus how far its highest peaks still show above it.
    float coverage = 0.0F;
    float lo = std::numeric_limits<float>::max();
    float hi = std::numeric_limits<float>::lowest();
    for (const auto& level : terrain_far_->levels()) {
        if (!level.map.valid()) continue;
        coverage = std::max(coverage, 0.375F * static_cast<float>(level.placement.extent()) * q);
        lo = std::min(lo, level.map.min_height);
        hi = std::max(hi, level.map.max_height);
    }
    lod.far_field = true;
    if (coverage > 0.0F) {
        const float horizon = engine::terrain::cdlod_horizon_distance(
            camera_pos.y - terrain_anchor_.y, lo, hi, engine::terrain::cdlod_planet_radius_m);
        lod.view_distance_m = std::min({lod.view_distance_m, coverage, horizon});
    }
    terrain_far_reach_ = coverage > 0.0F ? lod.view_distance_m : 0.0F;
    terrain_pass_.set_lod(lod);
}

} // namespace quat::app
