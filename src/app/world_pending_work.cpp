// WorldRuntime::pending_async_work: the world's asynchronous work that a
// capture must wait for (capture_settle.hpp, #408 / #409 / #215).

#include <chrono>
#include <future>
#include <string_view>
#include <vector>

#include "app/world_runtime.hpp"

namespace quat::app {

void WorldRuntime::pending_async_work(std::vector<std::string_view>& out) const {
    if (terrain_job_.valid() &&
        terrain_job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        out.emplace_back("terrain tile");
    }
    if (terrain_streamer_ && terrain_streamer_->busy()) out.emplace_back("terrain streaming");
    if (terrain_far_ && terrain_far_->busy()) out.emplace_back("terrain far field");
    // GPU tiles, the vista and the terrain texture sets.
    if (terrain_pass_.async_busy()) out.emplace_back("terrain GPU tiles / vista / texture sets");
    // A tile that just arrived fades in over terrain_fade_seconds of frames.
    if (terrain_pass_.fading()) out.emplace_back("terrain tile fade");
    if (particles_ && particles_->decoding()) out.emplace_back("particle flipbooks");
}

} // namespace quat::app
