// OceanPrefetcher — see include/engine/water/ocean_prefetch.hpp.

#include "engine/water/ocean_prefetch.hpp"

#include <utility>

namespace engine::water {

OceanPrefetcher::OceanPrefetcher() : worker_([this] { run(); }) {}

OceanPrefetcher::~OceanPrefetcher() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    worker_.join();
}

void OceanPrefetcher::wait_idle(std::unique_lock<std::mutex>& lock) {
    cv_.wait(lock, [this] { return !busy_; });
}

void OceanPrefetcher::request(std::shared_ptr<const OceanReference> ref, double time_s, int cascades,
                              std::vector<Region> regions, float margin_m, bool velocity) {
    {
        std::unique_lock lock(mutex_);
        wait_idle(lock);
        job_ = Job{std::move(ref), time_s, cascades, std::move(regions), margin_m, velocity};
        busy_ = true;
        ready_ = false;
    }
    cv_.notify_all();
}

OceanSnapshot& OceanPrefetcher::acquire(const std::shared_ptr<const OceanReference>& ref, double time_s,
                                        int cascades, bool velocity) {
    std::unique_lock lock(mutex_);
    const bool prefetched = (busy_ || ready_) && job_.ref == ref && job_.time_s == time_s &&
                            job_.cascades == cascades && job_.velocity == velocity;
    if (prefetched) {
        wait_idle(lock);
        std::swap(front_, back_); // the worker is idle: back_ is free
        front_ref_ = job_.ref;
        front_valid_ = true;
        ready_ = false;
        ++stats_.hits;
        return front_;
    }
    if (front_valid_ && front_ref_ == ref && front_.time_s() == time_s && front_.cascade_count() == cascades &&
        front_.has_velocity() == velocity) {
        return front_;
    }
    lock.unlock(); // the worker only ever touches back_
    front_.prepare(*ref, time_s, cascades, velocity);
    front_ref_ = ref;
    front_valid_ = true;
    ++stats_.misses;
    return front_;
}

void OceanPrefetcher::run() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return stop_ || (busy_ && !ready_); });
            if (stop_) return;
            job = job_;
        }
        back_.prepare(*job.ref, job.time_s, job.cascades, job.velocity);
        resolve_regions(back_, job.regions, job.margin_m);
        {
            const std::lock_guard lock(mutex_);
            busy_ = false;
            ready_ = true;
        }
        cv_.notify_all();
    }
}

void resolve_regions(OceanSnapshot& snap, std::span<const OceanPrefetcher::Region> regions, float margin_m) {
    for (int c = 0; c < snap.cascade_count(); ++c) {
        CascadeField& field = snap.cascade(c);
        for (const OceanPrefetcher::Region& r : regions) {
            const float reach = r.radius + margin_m;
            field.resolve_rows(r.xz.y - reach, r.xz.y + reach);
        }
    }
}

} // namespace engine::water
