#pragma once

// next_generation() — a process-wide, strictly increasing identity for a
// resource's content. A cache that must notice "the same name, new content"
// (a re-baked terrain tile whose new image view got a recycled handle value,
// an asset re-created at a reused address) compares generations instead of
// handles or pointers, which the allocator may hand out again (#501, from
// the #491 review). Never 0: 0 stands for "not set" in structs that carry one
// by hand.

#include <atomic>
#include <cstdint>

namespace engine::core {

[[nodiscard]] inline std::uint64_t next_generation() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter.fetch_add(1, std::memory_order_relaxed) + 1;
}

} // namespace engine::core
