#pragma once

// Terrain layer texture sets (ROADMAP R26.2): the cooked KTX2 textures of each
// set the terrain material uses, as three texture arrays (sRGB albedo, X/Y
// normal, packed roughness / occlusion / height) with one slice per set.
//
// Built-in sets live in <data root>/assets/terrain/sets/<set>/{albedo,normal,
// packed}.ktx2, written by `quat-cook --terrain-layer` (scripts/fetch-polyhaven.py
// cooks them from the CC0 Poly Haven sources assets/terrain/layers.json
// lists); project sets in their own folder, written by `quat-cook
// --terrain-set` (engine/terrain/texture_set.hpp). Every map is size-capped
// and must be a square power of two.
// They decode and transcode on worker threads (the device's best format: BC7
// / BC5, ASTC 4x4, else RGBA8); the arrays are rebuilt on the main thread
// once every requested set has finished. A set whose cooked files change on
// disk is reloaded (poll() rechecks about once a second). A set that is
// missing or does not match the others' extent / format / mip count is left
// out: its layers fall back to their tinted procedural colour (slice -1).
// Until the first build the arrays are 1x1 placeholders.

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/asset/texture_asset.hpp"
#include "engine/asset/texture_data.hpp"
#include "engine/core/error.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace engine::renderer {

class TerrainTextures {
public:
    [[nodiscard]] static std::expected<TerrainTextures, core::Error>
    create(rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer);

    TerrainTextures() = default;
    TerrainTextures(TerrainTextures&&) noexcept = default;
    TerrainTextures& operator=(TerrainTextures&&) noexcept = default;
    TerrainTextures(const TerrainTextures&) = delete;
    TerrainTextures& operator=(const TerrainTextures&) = delete;

    // Where sets are found: project sets (a folder path, texture_set.hpp)
    // under `project_root`; built-in sets in the project's
    // assets/terrain/sets/<set>, else the engine data root's. Sets already
    // requested are looked up again. Empty roots mean the working directory.
    void set_roots(const std::filesystem::path& project_root,
                   const std::filesystem::path& engine_root);

    // The sets the material uses (any order, duplicates allowed). Starts
    // loading sets not seen before; sets no longer used stay cached.
    void request(std::span<const std::string> sets);

    // Reloads every set whose cooked files changed on disk since it was
    // (or failed to be) loaded: size and time of the three maps, in each
    // folder the set may come from. Cheap (stat calls only).
    void recheck();

    // Main-thread upkeep: rechecks the sets about once a second, collects
    // finished loads and, once none is pending, rebuilds the arrays when the
    // set of loaded textures changed. Returns true when the views / slices
    // changed (descriptors must be rewritten). Old arrays are kept alive for
    // a few frames.
    [[nodiscard]] bool poll();

    // True while a set is loading, or loaded sets wait for the rebuild the
    // next poll() does (capture runs settle on it: src/app/capture_settle.hpp).
    [[nodiscard]] bool pending() const {
        for (const auto& [name, entry] : sets_) {
            if (entry.pending.valid()) return true;
        }
        return dirty_;
    }

    // Rechecks, blocks until every requested set has loaded or failed, then
    // poll()s (tools and tests that need the final arrays at once).
    [[nodiscard]] bool wait();

    // Array slice of `set`, or -1 when it has no textures.
    [[nodiscard]] int slice_of(const std::string& set) const;
    [[nodiscard]] float mean_mip() const { return static_cast<float>(mip_levels_ - 1); }
    [[nodiscard]] std::uint32_t textured_sets() const { return layers_; }

    [[nodiscard]] VkImageView albedo_view() const { return albedo_.view.handle(); }
    [[nodiscard]] VkImageView normal_view() const { return normal_.view.handle(); }
    [[nodiscard]] VkImageView packed_view() const { return packed_.view.handle(); }
    [[nodiscard]] VkSampler sampler() const { return sampler_.handle(); }

private:
    struct SetTextures {
        asset::TextureData albedo;
        asset::TextureData normal;
        asset::TextureData packed;
    };
    struct Entry {
        std::future<std::expected<SetTextures, core::Error>> pending;
        std::uint32_t pending_polls = 0; // core::async_result_ready
        std::optional<SetTextures> loaded;
        bool failed = false;
        std::string stamp; // files_stamp when the load started
    };
    struct Arrays {
        asset::TextureArray albedo;
        asset::TextureArray normal;
        asset::TextureArray packed;
    };

    [[nodiscard]] std::expected<void, core::Error> rebuild();
    void start(const std::string& set, Entry& entry);
    // Size and time of the set's cooked files in each folder it may be
    // loaded from ("" for an invalid name).
    [[nodiscard]] std::string files_stamp(const std::string& set) const;
    // Where a set's cooked files are read from: `folder` (generic,
    // relative) under `root`, the project or the engine data root. Files are
    // read through core::read_confined from `root` (#385).
    struct SetLocation {
        std::filesystem::path root;
        std::string           folder;
    };
    [[nodiscard]] std::expected<SetLocation, core::Error> set_dir(const std::string& set) const;

    rhi::GpuAllocator*         allocator_ = nullptr;
    rhi::TransferContext       transfer_{}; // handles only: copied
    std::filesystem::path      project_root_;
    std::filesystem::path      engine_root_;
    std::map<std::string, Entry, std::less<>> sets_;
    std::map<std::string, int, std::less<>> slices_;
    bool                       dirty_ = false;
    std::chrono::steady_clock::time_point next_check_{};

    asset::TextureArray albedo_;
    asset::TextureArray normal_;
    asset::TextureArray packed_;
    std::uint32_t       layers_ = 0;
    std::uint32_t       mip_levels_ = 1;
    rhi::Sampler        sampler_;
    std::vector<std::pair<int, Arrays>> retired_;
};

} // namespace engine::renderer
