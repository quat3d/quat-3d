// The process-wide WorldMap cache (ROADMAP R27.1).

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "engine/terrain/world_map.hpp"

namespace engine::terrain {

namespace {

struct Entry {
    VistaParams                                         params{};
    std::shared_future<std::shared_ptr<const WorldMap>> map;
};

constexpr std::size_t k_cached_worlds = 3;

std::mutex&         cache_mutex() {
    static std::mutex m;
    return m;
}
std::vector<Entry>& cache() {
    static std::vector<Entry> entries; // most recently used last
    return entries;
}

// Moves the entry for `params` to the back; returns it, or null.
Entry* touch(const VistaParams& params) {
    std::vector<Entry>& c = cache();
    const auto it = std::find_if(c.begin(), c.end(),
                                 [&](const Entry& e) { return same_world(e.params, params); });
    if (it == c.end()) return nullptr;
    std::rotate(it, it + 1, c.end());
    return &c.back();
}

void insert(Entry entry) {
    std::vector<Entry>& c = cache();
    c.push_back(std::move(entry));
    if (c.size() > k_cached_worlds) c.erase(c.begin());
}

} // namespace

std::shared_ptr<const WorldMap> world_map_for(const VistaParams& params,
                                              const std::atomic<bool>* cancel) {
    for (;;) {
        std::shared_future<std::shared_ptr<const WorldMap>> pending;
        std::promise<std::shared_ptr<const WorldMap>> mine;
        bool build = false;
        {
            const std::lock_guard lock(cache_mutex());
            if (Entry* e = touch(params)) {
                pending = e->map;
            } else {
                pending = mine.get_future().share();
                insert(Entry{params, pending});
                build = true;
            }
        }
        if (build) {
            WorldMap built = build_world_map(params, cancel);
            std::shared_ptr<const WorldMap> result;
            if (built.valid()) result = std::make_shared<const WorldMap>(std::move(built));
            if (!result) {
                // Cancelled: forget the entry so the next request rebuilds.
                const std::lock_guard lock(cache_mutex());
                std::erase_if(cache(), [&](const Entry& e) { return same_world(e.params, params); });
            }
            mine.set_value(result);
            return result;
        }
        // Wait for the other caller's build, but give up once cancelled (the
        // GPU synth retires worlds it no longer needs without blocking).
        while (pending.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) {
            if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return nullptr;
        }
        std::shared_ptr<const WorldMap> result = pending.get();
        if (result) return result;
        // Another caller's build was cancelled: build it ourselves, unless we
        // were cancelled too.
        if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) return nullptr;
    }
}

// Tests only (#604): no production code asks it, so its `nullptr` while the
// build is unfinished cannot make a capture timing-dependent. A production
// caller that falls back on `nullptr` would; it should wait through
// core::async_result_ready instead (the vista synth does, for its own world).
std::shared_ptr<const WorldMap> cached_world_map(const VistaParams& params) {
    std::shared_future<std::shared_ptr<const WorldMap>> pending;
    {
        const std::lock_guard lock(cache_mutex());
        Entry* e = touch(params);
        if (e == nullptr) return nullptr;
        pending = e->map;
    }
    if (pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
    return pending.get();
}

void clear_world_map_cache() {
    const std::lock_guard lock(cache_mutex());
    cache().clear();
}

} // namespace engine::terrain
