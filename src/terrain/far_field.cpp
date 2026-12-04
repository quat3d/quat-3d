#include "engine/terrain/far_field.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "engine/core/async_lockstep.hpp"
#include "engine/core/profile.hpp"
#include "engine/terrain/cdlod.hpp"

namespace engine::terrain {

std::future<Heightmap> GeneratorFarField::generate(const TerrainParams& params,
                                                   const FarFieldRequest& request,
                                                   CancelToken cancel) {
    return std::async(std::launch::async, [params, request, cancel = std::move(cancel)] {
        QUAT_THREAD_NAME("terrain far field");
        QUAT_ZONE_N("generate_far_field");
        return generate_region(params, request.origin_m, request.extent_m, request.resolution,
                               cancel.get());
    });
}

FarFieldStreamer::FarFieldStreamer(TerrainParams base, FarFieldConfig config,
                                   FarFieldSource* source)
    : base_(base), config_(config), source_(source) {
    config_.levels = std::min(config_.levels, 6U);
    config_.resolution = std::clamp(config_.resolution, 33U, 4097U);
    config_.first_extent_tiles = std::max(config_.first_extent_tiles, 1U);
    CdlodConfig c;
    c.tile_size_m = base.tile_size_m;
    c.tile_resolution = base.resolution;
    const CdlodLevels levels = cdlod_levels(c);
    quads_per_tile_ = levels.quads_per_tile;
    quad_m_ = levels.quad_m;
    levels_.resize(config_.levels);
}

FarFieldStreamer::~FarFieldStreamer() {
    if (cancel_) cancel_->store(true);
}

FarFieldPlacement FarFieldStreamer::desired(std::uint32_t index, glm::vec2 eye) const {
    FarFieldPlacement p;
    p.resolution = config_.resolution;
    const auto spans = static_cast<std::int64_t>(config_.resolution - 1);
    std::int64_t extent_tiles = config_.first_extent_tiles;
    for (std::uint32_t i = 0; i < index; ++i) extent_tiles *= 4;
    const std::int64_t wanted = extent_tiles * quads_per_tile_;
    p.step = static_cast<std::int32_t>(std::max<std::int64_t>(1, (wanted + spans / 2) / spans));
    // Centre snapped to an eighth of the extent (a whole number of texels).
    const std::int32_t snap = std::max(p.step, p.step * static_cast<std::int32_t>(spans / 8));
    const auto snapped = [snap](float e) {
        return static_cast<std::int32_t>(std::lround(e / static_cast<float>(snap))) * snap;
    };
    const glm::ivec2 centre(snapped(eye.x), snapped(eye.y));
    p.origin = centre - p.extent() / 2;
    return p;
}

bool FarFieldStreamer::needs(std::uint32_t index, glm::vec2 eye) const {
    const Level& level = levels_[index];
    if (!level.map.valid()) return true;
    const FarFieldPlacement& p = level.placement;
    const glm::vec2 c(p.centre());
    const float snap = static_cast<float>(std::max(p.step, p.extent() / 8));
    const glm::vec2 d = glm::abs(eye - c);
    return std::max(d.x, d.y) > snap;
}

FarFieldRequest FarFieldStreamer::request_for(const FarFieldPlacement& p) const {
    FarFieldRequest r;
    // Lattice 0 is tile (0,0)'s minimum corner, half a tile off the anchor.
    const float half_tile = 0.5F * base_.tile_size_m;
    r.origin_m = glm::vec2(p.origin) * quad_m_ - half_tile;
    r.extent_m = static_cast<float>(p.extent()) * quad_m_;
    r.resolution = p.resolution;
    return r;
}

std::vector<std::uint32_t> FarFieldStreamer::update(glm::vec2 eye, bool block) {
    std::vector<std::uint32_t> changed;
    if (source_ == nullptr || levels_.empty()) return changed;
    do {
        if (job_active_ && (block || core::async_result_ready(job_, job_polls_))) {
            Heightmap map = job_.get();
            job_active_ = false;
            if (map.valid() && map.resolution == job_placement_.resolution) {
                levels_[job_level_] = {job_placement_, std::move(map)};
                changed.push_back(job_level_);
            } else if (block) {
                break; // the source failed: do not ask it again in a loop
            }
        }
        if (job_active_) break;
        // Missing levels coarsest first, then stale ones finest first.
        std::optional<std::uint32_t> pick;
        for (std::uint32_t i = config_.levels; i-- > 0;) {
            if (!levels_[i].map.valid()) {
                pick = i;
                break;
            }
        }
        for (std::uint32_t i = 0; !pick && i < config_.levels; ++i) {
            if (needs(i, eye)) pick = i;
        }
        if (!pick) break;
        job_level_ = *pick;
        job_placement_ = desired(*pick, eye);
        cancel_ = make_cancel_token();
        job_ = source_->generate(base_, request_for(job_placement_), cancel_);
        job_polls_ = 0;
        job_active_ = true;
    } while (block);
    return changed;
}

} // namespace engine::terrain
