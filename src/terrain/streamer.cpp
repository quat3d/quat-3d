#include "engine/terrain/streamer.hpp"

#include <chrono>
#include <cmath>
#include <limits>

#include "engine/core/async_lockstep.hpp"

namespace engine::terrain {

TerrainStreamer::Events TerrainStreamer::update(glm::vec2 local_xz, bool block) {
    Events events;
    const float t = base_.tile_size_m;
    // Tile (0,0) is centred on the anchor: its span is [-t/2, t/2).
    const glm::ivec2 centre(static_cast<int>(std::floor(local_xz.x / t + 0.5F)),
                            static_cast<int>(std::floor(local_xz.y / t + 0.5F)));

    // Drop tiles outside the window.
    for (auto it = maps_.begin(); it != maps_.end();) {
        const glm::ivec2 d = it->first - centre;
        if (glm::abs(d.x) > radius_ || glm::abs(d.y) > radius_) {
            events.removed.push_back(it->first);
            it = maps_.erase(it);
        } else {
            ++it;
        }
    }

    do {
        // A CPU worker (`!job_external_`) lands in lockstep in a reproducible
        // run (core::async_result_ready, #604). An external GPU job
        // (`job_external_`) keeps the plain poll: its producer only
        // progresses between frames, so a lockstep wait on it would
        // deadlock the main thread; its arrival is frame-driven (the GPU tile
        // source's slices), not wall-clock driven.
        const bool ready =
            job_active_ && (job_external_
                                ? job_.wait_for(std::chrono::seconds(0)) == std::future_status::ready
                                : core::async_result_ready(job_, job_polls_));
        if (block && job_active_ && job_external_ && !ready) {
            // The backend only progresses between frames: regenerate on the CPU.
            if (cancel_) cancel_->store(true);
            job_ = {};
            job_active_ = false;
        }
        // Collect a finished job.
        if (job_active_ && (block || ready)) {
            Heightmap map = job_.get();
            job_active_ = false;
            const glm::ivec2 d = job_coord_ - centre;
            if (map.valid() && glm::abs(d.x) <= radius_ && glm::abs(d.y) <= radius_) {
                maps_.emplace(job_coord_, std::move(map));
                events.ready.push_back(job_coord_);
            } // else: the camera outran the job (or the backend shut down) — discard.
        }

        // Kick the nearest missing tile (one job in flight).
        if (!job_active_) {
            glm::ivec2 best{0, 0};
            int best_d2 = std::numeric_limits<int>::max();
            for (int dz = -radius_; dz <= radius_; ++dz) {
                for (int dx = -radius_; dx <= radius_; ++dx) {
                    const glm::ivec2 c = centre + glm::ivec2(dx, dz);
                    if (maps_.contains(c)) continue;
                    const int d2 = dx * dx + dz * dz;
                    if (d2 < best_d2) {
                        best_d2 = d2;
                        best = c;
                    }
                }
            }
            if (best_d2 == std::numeric_limits<int>::max()) break; // window full
            TerrainParams params = base_;
            params.world_tile = best;
            job_coord_ = best;
            job_external_ = !block && generator_ != nullptr && generator_->supports(params);
            cancel_ = make_cancel_token();
            job_ = job_external_ ? generator_->generate(params, cancel_)
                                 : generate_async(params, cancel_);
            job_polls_ = 0;
            job_active_ = true;
        }
    } while (block); // blocking mode drains the whole window synchronously

    return events;
}

} // namespace engine::terrain
