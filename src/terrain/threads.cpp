#include "engine/terrain/threads.hpp"

#include <atomic>

namespace engine::terrain {

namespace {
std::atomic<std::uint32_t> g_threads{0};
} // namespace

void set_generator_threads(std::uint32_t threads) {
    g_threads.store(threads, std::memory_order_relaxed);
}

std::uint32_t generator_threads() { return g_threads.load(std::memory_order_relaxed); }

} // namespace engine::terrain
