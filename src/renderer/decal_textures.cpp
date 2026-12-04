// Decal textures — see include/engine/renderer/decal_textures.hpp.

#include "engine/renderer/decal_textures.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <system_error>
#include <utility>
#include <vector>

#include "engine/asset/image_decode.hpp"
#include "engine/asset/ktx2_texture.hpp"
#include "engine/core/async_lockstep.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::renderer {

namespace {

// Decal sources are single images; 64 MiB is far above any sane one.
constexpr std::uintmax_t k_max_file_bytes = 64ULL << 20;
// Polls a replaced texture is kept for: more than the frames in flight.
constexpr int k_retire_polls = 4;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] const char* kind_name(DecalTextureKind kind) {
    switch (kind) {
        case DecalTextureKind::albedo: return "albedo";
        case DecalTextureKind::normal: return "normal";
        case DecalTextureKind::orm: return "orm";
    }
    return "albedo";
}

// Confined and read in one walk from the root that holds it (#385): a
// symlink in the project may point out of it, or be swapped for one between
// resolve() and this read on the worker thread.
[[nodiscard]] std::expected<std::vector<std::byte>, core::Error>
read_file(const std::filesystem::path& root, std::string_view path) {
    auto bytes = core::read_confined(root, path, k_max_file_bytes);
    if (!bytes) return std::unexpected(bytes.error().error());
    return std::move(*bytes);
}

[[nodiscard]] std::expected<asset::TextureData, core::Error>
decode(const std::filesystem::path& root, std::string_view path, DecalTextureKind kind,
       rhi::TextureCaps caps) {
    auto bytes = read_file(root, path);
    if (!bytes) return std::unexpected(bytes.error());
    const asset::TextureColorSpace space = kind == DecalTextureKind::albedo
                                               ? asset::TextureColorSpace::srgb
                                               : asset::TextureColorSpace::linear;
    if (asset::is_ktx2(*bytes)) {
        asset::Ktx2DecodeOptions options;
        options.caps = caps;
        options.role =
            kind == DecalTextureKind::normal ? asset::TextureRole::normal : asset::TextureRole::color;
        options.color_space = space;
        return asset::decode_ktx2(*bytes, options);
    }
    if (asset::is_png_or_jpeg(*bytes)) return asset::decode_png_jpeg(*bytes, space);
    return fail("not a PNG, JPEG or KTX2 image");
}

} // namespace

DecalTextures::~DecalTextures() {
    for (auto& [key, entry] : entries_) {
        if (entry.pending.valid()) entry.pending.wait();
    }
}

void DecalTextures::set_roots(const std::filesystem::path& project_root,
                              const std::filesystem::path& engine_root) {
    project_root_ = project_root;
    engine_root_ = engine_root;
}

void DecalTextures::begin_frame() {
    ++frame_;
    frame_slots_.clear();
    views_.clear();
    overflowed_ = false;
}

void DecalTextures::keep_alive(std::string_view albedo, std::string_view normal,
                               std::string_view orm) {
    const std::array<std::pair<std::string_view, DecalTextureKind>, 3> named{{
        {albedo, DecalTextureKind::albedo},
        {normal, DecalTextureKind::normal},
        {orm, DecalTextureKind::orm},
    }};
    for (const auto& [path, kind] : named) {
        if (path.empty()) continue;
        if (const auto it = entries_.find(Key{std::string(path), kind}); it != entries_.end()) {
            it->second.last_asked = frame_;
        }
    }
}

std::expected<glm::uvec3, DecalSlotMiss>
DecalTextures::slots(std::string_view albedo, std::string_view normal, std::string_view orm) {
    const std::array<std::pair<std::string_view, DecalTextureKind>, 3> wanted{{
        {albedo, DecalTextureKind::albedo},
        {normal, DecalTextureKind::normal},
        {orm, DecalTextureKind::orm},
    }};
    // Check all three first, so a decal that cannot draw takes no slot.
    std::array<Entry*, 3> fresh{};
    std::uint32_t added = 0;
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        const auto [path, kind] = wanted[i];
        if (path.empty()) continue;
        Key key{std::string(path), kind};
        if (frame_slots_.contains(key)) continue;
        auto [it, inserted] = entries_.try_emplace(std::move(key));
        Entry& entry = it->second;
        if (inserted) start(it->first, entry);
        entry.last_asked = frame_;
        if (!entry.texture) {
            // A failed reload keeps its texture, so no texture means the
            // first load is running, or ended in an error.
            const auto reason = entry.pending.valid() ? DecalSlotMiss::Reason::loading
                                                      : DecalSlotMiss::Reason::failed;
            return std::unexpected(DecalSlotMiss{reason, path, kind});
        }
        fresh[i] = &entry;
        ++added;
    }
    if (views_.size() + added > decal_max_textures) {
        overflowed_ = true;
        return std::unexpected(
            DecalSlotMiss{DecalSlotMiss::Reason::full, {}, DecalTextureKind::albedo});
    }
    glm::uvec3 out(decal_no_texture);
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        const auto [path, kind] = wanted[i];
        if (path.empty()) continue;
        Key key{std::string(path), kind};
        if (fresh[i] == nullptr) {
            out[static_cast<glm::length_t>(i)] = frame_slots_.at(key);
            continue;
        }
        const auto s = static_cast<std::uint32_t>(views_.size());
        views_.push_back(fresh[i]->texture->view.handle());
        frame_slots_.emplace(std::move(key), s);
        out[static_cast<glm::length_t>(i)] = s;
    }
    return out;
}

std::expected<DecalTextures::Location, core::Error>
DecalTextures::resolve(std::string_view path) const {
    auto found = core::find_file_in_roots(project_root_, engine_root_, path);
    if (!found) return std::unexpected(found.error().error);
    return Location{std::move(found->root), std::move(found->file)};
}

std::string DecalTextures::stamp_of(std::string_view path) const {
    auto where = resolve(path);
    if (!where) return "-";
    std::error_code ec;
    const std::uintmax_t bytes = std::filesystem::file_size(where->file, ec);
    if (ec) return "-";
    const auto time = std::filesystem::last_write_time(where->file, ec);
    return core::path_to_utf8(where->file) + ":" + std::to_string(bytes) + ":" +
           std::to_string(ec ? 0 : static_cast<long long>(time.time_since_epoch().count()));
}

void DecalTextures::start(const Key& key, Entry& entry) {
    entry.stamp = stamp_of(key.first);
    auto where = resolve(key.first);
    const DecalTextureKind kind = key.second;
    const rhi::TextureCaps caps = transfer_.texture_caps;
    entry.pending_polls = 0;
    entry.pending = std::async(std::launch::async,
                               [where = std::move(where), path = key.first, kind, caps]()
                                   -> std::expected<asset::TextureData, core::Error> {
        if (!where) return std::unexpected(where.error());
        return decode(where->root, path, kind, caps);
    });
}

bool DecalTextures::poll() {
    bool changed = false;
    for (auto it = retired_.begin(); it != retired_.end();) {
        it = --it->first <= 0 ? retired_.erase(it) : it + 1;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool recheck = hot_reload_ && now >= next_check_;
    if (recheck) next_check_ = now + recheck_interval_;
    for (auto it = entries_.begin(); it != entries_.end();) {
        auto& [key, entry] = *it;
        if (!entry.pending.valid() && frame_ > entry.last_asked + evict_after_) {
            // Nobody has asked for it for a while: drop it (its view is
            // retired like a replaced one, for the frames still in flight).
            if (entry.texture) retired_.emplace_back(k_retire_polls, std::move(entry.texture));
            it = entries_.erase(it);
            continue;
        }
        ++it;
        if (!entry.pending.valid()) {
            if (recheck && stamp_of(key.first) != entry.stamp) start(key, entry);
            continue;
        }
        if (!core::async_result_ready(entry.pending, entry.pending_polls)) continue;
        auto data = entry.pending.get();
        std::expected<asset::TextureAsset, core::Error> texture =
            data ? (allocator_ != nullptr
                        ? asset::upload_texture_data(*data, *allocator_, transfer_)
                        : std::expected<asset::TextureAsset, core::Error>(
                              std::unexpected(core::Error{"no device"})))
                 : std::unexpected(data.error());
        if (!texture) {
            // A failed reload keeps the texture it had. Once per path and
            // error: a load retried only when the file changes.
            if (entry.error != texture.error().message) {
                std::fprintf(stderr, "[warn] decals: %s texture '%s': %s; %s\n",
                             kind_name(key.second), key.first.c_str(),
                             texture.error().message.c_str(),
                             entry.texture ? "keeping the previous version"
                                           : "decals using it are not drawn");
            }
            entry.error = texture.error().message;
            continue;
        }
        if (entry.texture) retired_.emplace_back(k_retire_polls, std::move(entry.texture));
        entry.texture = std::make_shared<asset::TextureAsset>(std::move(*texture));
        entry.error.clear();
        changed = true;
    }
    return changed;
}

bool DecalTextures::wait() {
    for (auto& [key, entry] : entries_) {
        if (entry.pending.valid()) entry.pending.wait();
    }
    return poll();
}

bool DecalTextures::loading() const {
    for (const auto& [key, entry] : entries_) {
        if (entry.pending.valid()) return true;
    }
    return false;
}

std::optional<DecalTextureStatus> DecalTextures::status(std::string_view path,
                                                        DecalTextureKind kind) const {
    const auto it = entries_.find(Key{std::string(path), kind});
    if (it == entries_.end()) return std::nullopt;
    const Entry& e = it->second;
    if (e.texture) return DecalTextureStatus{DecalTextureState::loaded, {}};
    if (e.pending.valid()) return DecalTextureStatus{DecalTextureState::loading, {}};
    return DecalTextureStatus{DecalTextureState::failed, e.error};
}

} // namespace engine::renderer
