#pragma once

// OceanPrefetcher — evaluates the ocean's CPU reference one physics tick
// ahead on a worker thread (ROADMAP R16.1), so buoyancy does not block the
// main thread on inverse FFTs.
//
// Physics ticks come at known times (the ocean clock advances by the fixed
// step), so after tick k samples its snapshot the next one, at
// t + step, is requested at once: the worker runs its column transforms and
// the rows under the bodies while Jolt steps tick k (and, for the last tick
// of a frame, while the frame renders). acquire() at tick k + 1 then finds it
// ready. A snapshot's values do not depend on which thread computed them or
// which rows were resolved first (CascadeField), so results are the same as
// a synchronous evaluation, bit for bit.
//
// There is no engine thread pool yet (#254): this owns one std::thread
// (std::jthread is gated in libc++ 18), parked on a condition variable
// between requests. The handshake is one lock per tick, not per sample.

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "engine/water/ocean_reference.hpp"

namespace engine::water {

class OceanPrefetcher {
public:
    OceanPrefetcher();
    ~OceanPrefetcher();
    OceanPrefetcher(const OceanPrefetcher&) = delete;
    OceanPrefetcher& operator=(const OceanPrefetcher&) = delete;

    // A region the next tick will sample: world (x, z) centre and radius (m).
    // The worker resolves every row within it (plus the horizontal
    // displacement margin) ahead of time; others resolve on demand.
    struct Region {
        glm::vec2 xz{0.0F};
        float radius = 0.0F;
    };

    // Starts preparing `ref`'s first `cascades` cascades at `time_s` on the
    // worker (with the orbital velocity when `velocity`, R16.3). A request
    // still running is finished first.
    void request(std::shared_ptr<const OceanReference> ref, double time_s, int cascades,
                 std::vector<Region> regions, float margin_m, bool velocity = false);

    // The snapshot of `ref` at `time_s`: the prefetched one when it matches
    // (waiting for it if the worker is still busy), else prepared here. Valid
    // until the next acquire(); only the caller's thread touches it.
    [[nodiscard]] OceanSnapshot& acquire(const std::shared_ptr<const OceanReference>& ref, double time_s,
                                         int cascades, bool velocity = false);

    struct Stats {
        std::uint64_t hits = 0;   // acquire() served by a prefetch
        std::uint64_t misses = 0; // prepared on the caller's thread
    };
    [[nodiscard]] Stats stats() const { return stats_; }

private:
    struct Job {
        std::shared_ptr<const OceanReference> ref;
        double time_s = 0.0;
        int cascades = 0;
        std::vector<Region> regions;
        float margin_m = 0.0F;
        bool velocity = false;
    };
    void run();
    void wait_idle(std::unique_lock<std::mutex>& lock);

    std::mutex              mutex_;
    std::condition_variable cv_;
    bool                    stop_ = false;
    bool                    busy_ = false;  // the worker owns back_
    bool                    ready_ = false; // back_ holds job_'s snapshot
    Job                     job_;
    OceanSnapshot           front_; // the caller's
    OceanSnapshot           back_;  // the worker's
    std::shared_ptr<const OceanReference> front_ref_;
    bool                    front_valid_ = false;
    Stats                   stats_;
    std::thread             worker_;
};

// Resolves the rows of `snap`'s cascades that samples within `regions`
// (radius plus `margin_m`, the horizontal displacement bound) can touch.
void resolve_regions(OceanSnapshot& snap, std::span<const OceanPrefetcher::Region> regions, float margin_m);

} // namespace engine::water
