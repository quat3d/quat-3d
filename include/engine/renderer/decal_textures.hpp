#pragma once

// DecalTextures — the textures decals sample (ROADMAP R24.1), loaded by path
// and bound by DecalPass as an array of slots.
//
// A path is project-relative (confined to the project root; a path leading
// out of it fails) and is looked up in the project first, then in the
// engine's data root (built-in decals). PNG / JPEG decode to RGBA8 with a
// generated mip chain; KTX2 (Basis or raw, as `quat-cook` writes) is
// transcoded to the device's best format for the texture's kind — the same
// decoders and upload as glTF material textures. The albedo is sampled as
// sRGB, normal and ORM maps as linear.
//
// Files decode on worker threads; poll() (main thread, once a frame) uploads
// the finished ones and, about once a second, reloads files that changed on
// disk. Replaced textures are released a few frames later, so a frame in
// flight never samples a destroyed view.
//
// Per frame: begin_frame(), then slot() for each decal texture, then views()
// is the slot table DecalPass binds. A texture not loaded yet (or failed)
// has no slot; the decal draws without it.

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>

#include "engine/asset/texture_asset.hpp"
#include "engine/asset/texture_data.hpp"
#include "engine/core/error.hpp"
#include "engine/renderer/decal.hpp"
#include "engine/rhi/gpu_allocator.hpp"

namespace engine::renderer {

enum class DecalTextureKind : std::uint8_t { albedo, normal, orm };

// Where a texture's load stands (decal.query reports it).
enum class DecalTextureState : std::uint8_t { loading, loaded, failed };
struct DecalTextureStatus {
    DecalTextureState state = DecalTextureState::loading;
    std::string       error; // failed: why
};

class DecalTextures {
public:
    DecalTextures() = default;
    DecalTextures(rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer)
        : allocator_(&allocator), transfer_(transfer) {}
    ~DecalTextures();
    DecalTextures(DecalTextures&&) noexcept = default;
    DecalTextures& operator=(DecalTextures&&) noexcept = default;
    DecalTextures(const DecalTextures&) = delete;
    DecalTextures& operator=(const DecalTextures&) = delete;

    // Project root (paths are confined to it) and engine data root (the
    // fallback for built-in decals). Empty: the working directory / none.
    void set_roots(const std::filesystem::path& project_root,
                   const std::filesystem::path& engine_root);

    // Clears this frame's slot table.
    void begin_frame();
    // The slot of `path` loaded as `kind` in this frame's table (added on
    // first use), or decal_no_texture while it is loading, when it failed,
    // when the path is empty, or when the table is full (decal_max_textures).
    // Starts loading a path not seen before.
    [[nodiscard]] std::uint32_t slot(std::string_view path, DecalTextureKind kind);
    // This frame's table: slot -> image view.
    [[nodiscard]] std::span<const VkImageView> views() const { return views_; }
    // Whether the last frame asked for more textures than fit.
    [[nodiscard]] bool overflowed() const { return overflowed_; }

    // Main-thread upkeep: uploads finished loads, reloads changed files
    // about once a second, releases replaced textures. Returns true when a
    // texture was added or replaced.
    bool poll();
    // Blocks until every pending load finished, then poll()s (tests, tools).
    bool wait();

    // The load state of `path` as `kind`; nullopt when it was never asked for.
    [[nodiscard]] std::optional<DecalTextureStatus> status(std::string_view path,
                                                           DecalTextureKind kind) const;

private:
    struct Entry {
        std::future<std::expected<asset::TextureData, core::Error>> pending;
        std::shared_ptr<asset::TextureAsset> texture;
        std::string error;
        std::string stamp; // size and time of the file the load started from
    };
    using Key = std::pair<std::string, DecalTextureKind>;

    void start(const Key& key, Entry& entry);
    [[nodiscard]] std::expected<std::filesystem::path, core::Error>
    resolve(std::string_view path) const;
    [[nodiscard]] std::string stamp_of(std::string_view path) const;

    rhi::GpuAllocator*    allocator_ = nullptr; // non-owning
    rhi::TransferContext  transfer_{};          // handles only
    std::filesystem::path project_root_;
    std::filesystem::path engine_root_;
    std::map<Key, Entry> entries_;
    std::map<Key, std::uint32_t> frame_slots_;
    std::vector<VkImageView> views_;
    bool overflowed_ = false;
    std::chrono::steady_clock::time_point next_check_{};
    // Replaced textures and the polls left before they are released.
    std::vector<std::pair<int, std::shared_ptr<asset::TextureAsset>>> retired_;
};

} // namespace engine::renderer
