#pragma once

// Gathering the RTS map's integer sources from the scene, a few rows at a
// time (ROADMAP G21.0b, #611). The float world (terrain heightmaps, static
// box colliders, the navmesh) is read on the main thread, since the
// registry, the streamer's tiles and the navmesh belong to it; a gather over
// a big map therefore runs as steps spread over frames (RtsMapBakeJob) and
// the scene can change between them. Each step compares a stamp of
// everything the gather reads with the one taken when it began: if it moved
// the gather starts over, so a source is never a mix of two scenes.
//
// How a cell is decided is documented in rts_map_bake.hpp.

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/scene/rts_map_bake.hpp"

namespace engine::scene {

// What a gather reads from the running application, fresh for every call
// (the streamer may load or drop tiles between frames): the pointers are
// only used during the call they are passed to.
struct RtsMapGatherView {
    std::span<const NavTerrainTile> tiles;
    const nav::NavMesh* navmesh = nullptr;
};

// A static box that can block cells, as the gather snapshots it.
struct RtsMapBlocker {
    glm::mat4 inverse;
    glm::vec3 centre; // local-space centre (the collider offset)
    glm::vec3 half;
    glm::vec2 min_xz, max_xz; // world AABB on the ground plane
};

// A fingerprint of everything a gather reads: the tiles (place, size, edit
// revision), the static boxes and the navmesh bake. Cheap: O(tiles +
// colliders).
[[nodiscard]] std::uint64_t rts_map_scene_stamp(entt::registry& registry, const RtsMapGatherView& view);

class RtsMapGatherer {
public:
    // A gather restarted this many times (the scene kept changing) fails.
    static constexpr std::uint32_t k_max_restarts = 3;

    explicit RtsMapGatherer(const RtsMapBakeSettings& settings);

    // Validates the settings, sizes the grids, snapshots the blockers and
    // takes the stamp. Called again by step() when the scene moved.
    [[nodiscard]] std::expected<void, core::Error> begin(entt::registry& registry, const RtsMapGatherView& view);
    // Gathers up to `max_rows` more rows; true when the source is complete.
    // Compares the scene's stamp first (see above) and, if it moved, starts
    // over and gathers nothing this call.
    [[nodiscard]] std::expected<bool, core::Error> step(entt::registry& registry, const RtsMapGatherView& view,
                                                        std::uint32_t max_rows);
    // The same without the stamp comparison, for a caller that just called
    // step() on this thread in the same frame (a time-budgeted loop: nothing
    // can change the scene between its slices, and the stamp costs more than
    // a few rows).
    [[nodiscard]] std::expected<bool, core::Error> step_rows(const RtsMapGatherView& view, std::uint32_t max_rows);

    [[nodiscard]] std::uint32_t progress_permille() const;
    [[nodiscard]] std::uint32_t restarts() const { return restarts_; }
    [[nodiscard]] std::uint64_t stamp() const { return stamp_; }
    [[nodiscard]] const RtsMapBakeSettings& settings() const { return settings_; }
    // The finished source (call after step() returned true).
    [[nodiscard]] sim::RtsMapSource take() { return std::move(source_); }
    [[nodiscard]] const sim::RtsMapSource& source() const { return source_; }

private:
    RtsMapBakeSettings settings_;
    sim::RtsMapSource source_;
    std::vector<RtsMapBlocker> blockers_;
    // A bucket per sector listing the blockers whose footprint can reach one
    // of its cells, in blocker order (the exact box test still decides): a
    // cell meets a handful of blockers, not all of them.
    std::vector<std::vector<std::uint32_t>> buckets_;
    std::uint32_t bucket_columns_ = 0;
    std::uint64_t stamp_ = 0;
    std::uint32_t row_ = 0;
    std::uint32_t restarts_ = 0;
    float origin_x_ = 0.0F;
    float origin_z_ = 0.0F;
};

} // namespace engine::scene
