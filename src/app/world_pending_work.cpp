// WorldRuntime::pending_async_work: the world's asynchronous work that a
// capture must wait for (capture_settle.hpp, #408 / #409 / #215).

#include <string_view>
#include <vector>

#include "app/capture_settle.hpp"
#include "app/world_runtime.hpp"

namespace quat::app {

void WorldRuntime::pending_async_work(std::vector<std::string_view>& out) const {
    // Until update_terrain() has applied it: a job that finished this frame
    // lands after the scene is gathered (#419 review).
    if (pending_until_consumed(terrain_job_)) out.emplace_back("terrain tile");
    if (terrain_streamer_ && terrain_streamer_->busy()) out.emplace_back("terrain streaming");
    if (terrain_far_ && terrain_far_->busy()) out.emplace_back("terrain far field");
    // GPU tiles, the vista and the terrain texture sets.
    if (terrain_pass_.async_busy()) out.emplace_back("terrain GPU tiles / vista / texture sets");
    // A tile that just arrived fades in over terrain_fade_seconds of frames.
    if (terrain_pass_.fading()) out.emplace_back("terrain tile fade");
    if (particles_ && particles_->decoding()) out.emplace_back("particle flipbooks");
}

CaptureSettle::Step WorldRuntime::capture_step(CaptureSettle& settle, double now_s) const {
    std::vector<std::string_view> pending;
    pending_async_work(pending);
    return settle.step(pending, now_s);
}

void WorldRuntime::observe_capture(CaptureSettle& settle) const {
    std::vector<std::string_view> pending;
    pending_async_work(pending);
    settle.observe(pending);
}

} // namespace quat::app
