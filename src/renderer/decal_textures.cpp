// Decal textures — see include/engine/renderer/decal_textures.hpp.

#include "engine/renderer/decal_textures.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <system_error>
#include <vector>

#include "engine/asset/image_decode.hpp"
#include "engine/asset/ktx2_texture.hpp"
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

[[nodiscard]] std::expected<std::vector<std::byte>, core::Error>
read_file(const std::filesystem::path& path) {
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    if (ec) return fail("cannot read the file");
    if (size > k_max_file_bytes) {
        return fail(std::to_string(size) + " bytes, over the limit of " +
                    std::to_string(k_max_file_bytes));
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    std::ifstream in(path, std::ios::binary);
    if (!in || !in.read(reinterpret_cast<char*>(bytes.data()),
                        static_cast<std::streamsize>(bytes.size()))) {
        return fail("cannot read the file");
    }
    return bytes;
}

[[nodiscard]] std::expected<asset::TextureData, core::Error>
decode(const std::filesystem::path& path, DecalTextureKind kind, rhi::TextureCaps caps) {
    auto bytes = read_file(path);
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
    frame_slots_.clear();
    views_.clear();
    overflowed_ = false;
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

std::expected<std::filesystem::path, core::Error>
DecalTextures::resolve(std::string_view path) const {
    const std::filesystem::path project =
        project_root_.empty() ? std::filesystem::path(".") : project_root_;
    auto own = core::confine_to_root(project, path);
    if (!own) return std::unexpected(own.error());
    std::error_code ec;
    if (std::filesystem::is_regular_file(*own, ec)) return *own;
    if (!engine_root_.empty()) {
        if (auto builtin = core::confine_to_root(engine_root_, path);
            builtin && std::filesystem::is_regular_file(*builtin, ec)) {
            return *builtin;
        }
    }
    return fail("no such file in the project");
}

std::string DecalTextures::stamp_of(std::string_view path) const {
    auto where = resolve(path);
    if (!where) return "-";
    std::error_code ec;
    const std::uintmax_t bytes = std::filesystem::file_size(*where, ec);
    if (ec) return "-";
    const auto time = std::filesystem::last_write_time(*where, ec);
    return core::path_to_utf8(*where) + ":" + std::to_string(bytes) + ":" +
           std::to_string(ec ? 0 : static_cast<long long>(time.time_since_epoch().count()));
}

void DecalTextures::start(const Key& key, Entry& entry) {
    entry.stamp = stamp_of(key.first);
    auto where = resolve(key.first);
    const DecalTextureKind kind = key.second;
    const rhi::TextureCaps caps = transfer_.texture_caps;
    entry.pending = std::async(std::launch::async, [where = std::move(where), kind, caps]()
                                   -> std::expected<asset::TextureData, core::Error> {
        if (!where) return std::unexpected(where.error());
        return decode(*where, kind, caps);
    });
}

bool DecalTextures::poll() {
    bool changed = false;
    for (auto it = retired_.begin(); it != retired_.end();) {
        it = --it->first <= 0 ? retired_.erase(it) : it + 1;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool recheck = now >= next_check_;
    if (recheck) next_check_ = now + std::chrono::seconds(1);
    for (auto& [key, entry] : entries_) {
        if (!entry.pending.valid()) {
            if (recheck && stamp_of(key.first) != entry.stamp) start(key, entry);
            continue;
        }
        if (entry.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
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
