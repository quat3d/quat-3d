#pragma once

// Per-entity cache of the GPU decal records (ROADMAP R24.1, #469): the CPU
// gather made one make_decal_gpu (a matrix inverse) per decal per frame;
// scenes with thousands of bullet holes or footprints pay that for decals
// that did not move. The record is rebuilt only when the entity's world
// matrix or look differs from the last time it was asked for; entries for
// entities no longer asked for are dropped when the frame ends.

#include <cstdint>
#include <optional>
#include <unordered_map>

#include <glm/glm.hpp>

#include "engine/renderer/decal.hpp"

namespace engine::renderer {

class DecalGpuCache {
public:
    // The record for `key`'s decal (nullptr: a degenerate box, which covers
    // nothing). Valid until the next call that adds an entry.
    [[nodiscard]] const DecalGpu* get(std::uint32_t key, const glm::mat4& world, const DecalLook& look);
    // Drops the entries not asked for since the last end_frame, and resets
    // the counters below.
    void end_frame();

    // This frame's make_decal_gpu calls and cache hits (tests, debug stats).
    [[nodiscard]] std::uint32_t rebuilt() const { return rebuilt_; }
    [[nodiscard]] std::uint32_t reused() const { return reused_; }
    [[nodiscard]] std::size_t size() const { return entries_.size(); }

private:
    struct Entry {
        glm::mat4               world{1.0F};
        DecalLook               look{};
        std::optional<DecalGpu> gpu;
        bool                    seen = false;
    };
    std::unordered_map<std::uint32_t, Entry> entries_;
    std::uint32_t                            rebuilt_ = 0;
    std::uint32_t                            reused_ = 0;
};

} // namespace engine::renderer
