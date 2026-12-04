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
// the finished ones and, when hot reload is on (set_hot_reload: editor
// builds only), reloads files that changed on disk, about once a second.
// Replaced textures are released a few frames later, so a frame in flight
// never samples a destroyed view. A texture that neither slots() nor
// keep_alive() has named in `evict_after_frames` frames is dropped the same
// way (#469), so a long session does not keep every texture it ever named;
// the caller keeps alive the textures of every live decal, drawn or not, so
// one that is merely out of view (or culled) is never evicted and does not
// pop in when it returns. The frame count is begin_frame()'s: call it every
// frame.
//
// Per frame: begin_frame(), then slots() for each decal, then views() is the
// slot table DecalPass binds. A decal draws only once every texture it names
// is loaded and fits in the table: without its albedo's alpha it would paint
// its whole box (review of #453), so slots() reports why it cannot draw yet.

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

#include <glm/vec3.hpp>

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

// Why a decal cannot draw this frame (DecalTextures::slots).
struct DecalSlotMiss {
    enum class Reason : std::uint8_t {
        loading, // a texture is still decoding or not uploaded yet
        failed,  // a texture failed to load (missing file, bad image)
        full,    // its textures do not fit in this frame's table
    };
    Reason           reason = Reason::loading;
    std::string_view path; // the texture that is loading / failed (empty for full)
    DecalTextureKind kind = DecalTextureKind::albedo;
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

    // Watches the loaded files for changes (a stat per texture about once a
    // second, `interval` apart) and reloads those that changed. Off by
    // default: hot reload is for editor builds.
    void set_hot_reload(bool enabled, std::chrono::milliseconds interval = std::chrono::seconds(1)) {
        hot_reload_ = enabled;
        recheck_interval_ = interval;
    }
    // Frames a texture may go unasked-for before it is dropped (default
    // k_default_evict_frames). Dropped textures are loaded again when a decal
    // names them.
    void set_evict_after_frames(std::uint64_t frames) { evict_after_ = frames; }
    static constexpr std::uint64_t k_default_evict_frames = 1800; // 30 s at 60 fps
    // Polls a replaced or evicted texture is kept for: more than the frames
    // in flight, so one that is still being sampled is never destroyed.
    static constexpr int k_retire_polls = 4;
    // Textures replaced or evicted and not yet released (tests).
    [[nodiscard]] std::size_t retired_count() const { return retired_.size(); }

    // Clears this frame's slot table and advances the frame count.
    void begin_frame();
    // Marks a decal's textures as in use this frame without putting them in
    // the table or starting a load (a decal the view culls still owns them).
    void keep_alive(std::string_view albedo, std::string_view normal, std::string_view orm);
    // The slots of one decal's albedo, normal map and ORM in this frame's
    // table (decal_no_texture for an empty path), all added together or none:
    // a miss when one of them is loading or failed, or when they do not fit
    // (decal_max_textures). Starts loading paths not seen before. The miss's
    // path views the argument it names.
    [[nodiscard]] std::expected<glm::uvec3, DecalSlotMiss>
    slots(std::string_view albedo, std::string_view normal, std::string_view orm);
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
    // Whether a load is still running or waiting for poll() to upload it
    // (pending work for a capture to wait on).
    [[nodiscard]] bool loading() const;

    // The load state of `path` as `kind`; nullopt when it was never asked for.
    [[nodiscard]] std::optional<DecalTextureStatus> status(std::string_view path,
                                                           DecalTextureKind kind) const;

private:
    struct Entry {
        std::future<std::expected<asset::TextureData, core::Error>> pending;
        std::uint32_t pending_polls = 0; // core::async_result_ready
        std::shared_ptr<asset::TextureAsset> texture;
        std::string error;
        std::string stamp; // size and time of the file the load started from
        std::uint64_t last_asked = 0; // frame_ when a decal last named it
    };
    using Key = std::pair<std::string, DecalTextureKind>;

    void start(const Key& key, Entry& entry);
    // Where a texture is: the root holding it (the project, else the engine
    // data root) and the file there, for its change stamp. The worker reads it
    // through core::read_confined from `root` (#385).
    struct Location {
        std::filesystem::path root;
        std::filesystem::path file;
    };
    [[nodiscard]] std::expected<Location, core::Error> resolve(std::string_view path) const;
    [[nodiscard]] std::string stamp_of(std::string_view path) const;

    rhi::GpuAllocator*    allocator_ = nullptr; // non-owning
    rhi::TransferContext  transfer_{};          // handles only
    std::filesystem::path project_root_;
    std::filesystem::path engine_root_;
    std::map<Key, Entry> entries_;
    std::map<Key, std::uint32_t> frame_slots_;
    std::vector<VkImageView> views_;
    bool overflowed_ = false;
    bool hot_reload_ = false;
    std::chrono::milliseconds recheck_interval_ = std::chrono::seconds(1);
    std::uint64_t evict_after_ = k_default_evict_frames;
    std::uint64_t frame_ = 0; // begin_frame() count
    std::chrono::steady_clock::time_point next_check_{};
    // Replaced textures and the polls left before they are released.
    std::vector<std::pair<int, std::shared_ptr<asset::TextureAsset>>> retired_;
};

} // namespace engine::renderer
