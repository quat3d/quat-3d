// Terrain layer texture sets as texture arrays (see
// engine/renderer/terrain_textures.hpp).

#include "engine/renderer/terrain_textures.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <system_error>

#include "engine/asset/ktx2_texture.hpp"
#include "engine/core/async_lockstep.hpp"
#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "engine/terrain/texture_set.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"terrain textures: " + std::move(what)});
}

// Frames an array replaced by a rebuild stays alive (frames in flight + 1).
constexpr int k_retire_frames = 3;

// Cap on one cooked map (a 4096^2 RGBA8 chain with mips is ~90 MB).
constexpr std::uintmax_t k_max_cooked_bytes = 128ULL << 20;

// A 1x1 RGBA8 placeholder array (never sampled: every slice is -1).
[[nodiscard]] std::expected<asset::TextureArray, core::Error>
placeholder(rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer,
            asset::TextureColorSpace space, std::uint32_t texel) {
    asset::TextureData d;
    d.pixels = asset::PixelBuffer::allocate(4);
    if (d.pixels.empty()) return fail("out of memory");
    std::memcpy(d.pixels.data(), &texel, 4);
    d.width = 1;
    d.height = 1;
    d.color_space = space;
    d.format = asset::TexelFormat::rgba8;
    d.levels.push_back({0, 4, 1, 1});
    const asset::TextureData* layers[] = {&d};
    return asset::upload_texture_array(layers, allocator, transfer);
}

[[nodiscard]] bool same_layout(const asset::TextureData& a, const asset::TextureData& b) {
    return a.width == b.width && a.height == b.height && a.format == b.format &&
           a.color_space == b.color_space && a.swizzle == b.swizzle &&
           a.levels.size() == b.levels.size();
}

} // namespace

std::expected<TerrainTextures, core::Error>
TerrainTextures::create(rhi::GpuAllocator& allocator, const rhi::TransferContext& transfer) {
    TerrainTextures out;
    out.allocator_ = &allocator;
    out.transfer_ = transfer;
    auto albedo = placeholder(allocator, transfer, asset::TextureColorSpace::srgb, 0xFF808080U);
    auto normal = placeholder(allocator, transfer, asset::TextureColorSpace::linear, 0xFFFF8080U);
    auto packed = placeholder(allocator, transfer, asset::TextureColorSpace::linear, 0xFF80FFE6U);
    if (!albedo) return std::unexpected(albedo.error());
    if (!normal) return std::unexpected(normal.error());
    if (!packed) return std::unexpected(packed.error());
    out.albedo_ = std::move(*albedo);
    out.normal_ = std::move(*normal);
    out.packed_ = std::move(*packed);
    // Repeat addressing over every mip, anisotropic: ground is seen at
    // grazing angles.
    auto sampler = rhi::create_sampler(transfer.device, rhi::SamplerAddress::repeat, 16,
                                       std::min(transfer.max_anisotropy, 16.0F));
    if (!sampler) return std::unexpected(sampler.error());
    out.sampler_ = std::move(*sampler);
    return out;
}

void TerrainTextures::set_roots(const std::filesystem::path& project_root,
                                const std::filesystem::path& engine_root) {
    if (project_root == project_root_ && engine_root == engine_root_) return;
    project_root_ = project_root;
    engine_root_ = engine_root;
    for (auto& [name, entry] : sets_) {
        if (entry.pending.valid()) continue; // finishes against the old roots
        entry.loaded.reset();
        entry.failed = false;
        start(name, entry);
    }
    dirty_ = true;
}

std::expected<TerrainTextures::SetLocation, core::Error>
TerrainTextures::set_dir(const std::string& set) const {
    if (auto ok = terrain::validate_texture_set_name(set); !ok) return fail(ok.error().message);
    const std::filesystem::path rel = terrain::texture_set_folder(set);
    std::error_code ec;
    if (terrain::is_builtin_texture_set(set)) {
        // The game's own copy wins; else the engine's (a game run from its
        // project folder during development).
        // Same rule as quat-pack: a copy counts only when it is complete.
        const std::filesystem::path own = project_root_ / rel;
        if (terrain::has_cooked_texture_set(own)) {
            return SetLocation{project_root_, core::path_to_generic_utf8(rel)};
        }
        if (!engine_root_.empty() && std::filesystem::is_directory(engine_root_ / rel, ec)) {
            return SetLocation{engine_root_, core::path_to_generic_utf8(rel)};
        }
        return fail("set not cooked (" + core::path_to_generic_utf8(rel) +
                    "; fetch it with scripts/fetch-polyhaven.py assets/terrain/layers.json)");
    }
    // Project sets: a validated relative path, confined to the project root.
    const std::filesystem::path root = project_root_.empty() ? std::filesystem::path(".") : project_root_;
    auto dir = core::confine_to_root(root, set);
    if (!dir) return fail("'" + set + "': " + dir.error().message);
    switch (terrain::texture_set_state(core::ConfinedRoot{root, set})) {
        case terrain::TextureSetState::missing:
            return fail("no folder '" + set + "' in the project");
        case terrain::TextureSetState::uncooked:
            return fail("'" + set + "' is not cooked (run quat-cook --terrain-set " + set + ")");
        case terrain::TextureSetState::stale:
            std::fprintf(stderr,
                         "[terrain] texture set \"%s\": the cooked files are not from the current "
                         "sources (re-run quat-cook --terrain-set %s)\n",
                         set.c_str(), set.c_str());
            break;
        case terrain::TextureSetState::cooked: break;
    }
    return SetLocation{root, core::path_to_generic_utf8(core::path_from_utf8(set).lexically_normal())};
}

std::string TerrainTextures::files_stamp(const std::string& set) const {
    if (!terrain::validate_texture_set_name(set)) return {};
    const std::filesystem::path rel = terrain::texture_set_folder(set);
    std::string out;
    const auto dir_stamp = [&](const std::filesystem::path& dir) {
        for (const std::string_view f : terrain::texture_set_cooked_files) {
            std::error_code ec;
            const std::filesystem::path p = dir / std::string(f);
            const std::uintmax_t bytes = std::filesystem::file_size(p, ec);
            if (ec) {
                out += "-;";
                continue;
            }
            const auto time = std::filesystem::last_write_time(p, ec);
            out += std::to_string(bytes) + ":" +
                   std::to_string(ec ? 0 : static_cast<long long>(time.time_since_epoch().count())) + ";";
        }
    };
    dir_stamp(project_root_ / rel);
    if (terrain::is_builtin_texture_set(set) && !engine_root_.empty()) dir_stamp(engine_root_ / rel);
    return out;
}

void TerrainTextures::recheck() {
    for (auto& [name, entry] : sets_) {
        if (entry.pending.valid()) continue;
        if (files_stamp(name) == entry.stamp) continue;
        std::fprintf(stderr, "[terrain] texture set \"%s\" changed on disk: reloading\n", name.c_str());
        start(name, entry);
    }
}

void TerrainTextures::start(const std::string& set, Entry& entry) {
    entry.stamp = files_stamp(set);
    auto where = set_dir(set);
    // Logged at once (the load finishes later): package smoke tests check
    // that a terrain finds its sets (#187).
    if (where) {
        std::fprintf(stderr, "[terrain] texture set \"%s\" found: %s\n", set.c_str(),
                     core::path_to_utf8(where->root / core::path_from_utf8(where->folder)).c_str());
    }
    asset::Ktx2DecodeOptions options;
    options.caps = transfer_.texture_caps;
    entry.pending_polls = 0;
    entry.pending = std::async(std::launch::async, [where = std::move(where), options]() mutable
                               -> std::expected<SetTextures, core::Error> {
        if (!where) return std::unexpected(where.error());
        const SetLocation& at = *where;
        std::error_code ec;
        if (!std::filesystem::is_directory(at.root / core::path_from_utf8(at.folder), ec)) {
            return fail("set not cooked (" + at.folder + ")");
        }
        SetTextures t;
        const auto load = [&](const char* file, asset::TextureRole role,
                              asset::TextureColorSpace space, asset::TextureData& out)
            -> std::expected<void, core::Error> {
            // Read by walking from the root (#385): a folder swapped for a
            // symlink after set_dir checked it cannot redirect the read.
            auto bytes = core::read_confined(at.root, at.folder + "/" + file, k_max_cooked_bytes);
            if (!bytes) {
                if (bytes.error().kind == core::ConfinedError::Kind::not_found) {
                    return fail(std::string(file) + ": missing");
                }
                return fail(std::string(file) + ": " + bytes.error().message);
            }
            asset::Ktx2DecodeOptions o = options;
            o.role = role;
            o.color_space = space;
            auto data = asset::decode_ktx2(*bytes, o);
            if (!data) return fail(std::string(file) + ": " + data.error().message);
            if (data->levels.empty()) return fail(std::string(file) + ": no mip levels");
            if (data->width != data->height || (data->width & (data->width - 1)) != 0 ||
                data->width > terrain::max_texture_set_size) {
                return fail(std::string(file) + ": " + std::to_string(data->width) + "x" +
                            std::to_string(data->height) + " is not a square power of two of at most " +
                            std::to_string(terrain::max_texture_set_size));
            }
            out = std::move(*data);
            return {};
        };
        if (auto r = load("albedo.ktx2", asset::TextureRole::color, asset::TextureColorSpace::srgb,
                          t.albedo);
            !r) {
            return std::unexpected(r.error());
        }
        if (auto r = load("normal.ktx2", asset::TextureRole::normal,
                          asset::TextureColorSpace::linear, t.normal);
            !r) {
            return std::unexpected(r.error());
        }
        if (auto r = load("packed.ktx2", asset::TextureRole::color,
                          asset::TextureColorSpace::linear, t.packed);
            !r) {
            return std::unexpected(r.error());
        }
        return t;
    });
}

void TerrainTextures::request(std::span<const std::string> sets) {
    for (const std::string& set : sets) {
        if (set.empty() || sets_.contains(set)) continue;
        Entry& entry = sets_[set];
        start(set, entry);
    }
}

bool TerrainTextures::poll() {
    // Re-cooked sets (quat-mcp's terrain_set, quat-cook, an editor import)
    // and sets cooked after a failed load are picked up within a second.
    const auto now = std::chrono::steady_clock::now();
    if (now >= next_check_) {
        next_check_ = now + std::chrono::seconds(1);
        recheck();
    }
    for (auto it = retired_.begin(); it != retired_.end();) {
        if (--it->first <= 0) {
            it = retired_.erase(it);
        } else {
            ++it;
        }
    }
    bool pending = false;
    for (auto& [name, entry] : sets_) {
        if (!entry.pending.valid()) continue;
        if (!core::async_result_ready(entry.pending, entry.pending_polls)) {
            pending = true;
            continue;
        }
        auto result = entry.pending.get();
        if (result) {
            entry.loaded = std::move(*result);
            entry.failed = false;
            std::fprintf(stderr, "[terrain] texture set \"%s\" loaded\n", name.c_str());
        } else {
            // A reload that fails drops the old textures too: draw what is
            // on disk (nothing), not what was.
            entry.loaded.reset();
            entry.failed = true;
            std::fprintf(stderr, "[terrain] texture set \"%s\" unavailable (%s): untextured\n",
                         name.c_str(), result.error().message.c_str());
        }
        dirty_ = true;
    }
    if (pending || !dirty_) return false;
    dirty_ = false;
    if (auto r = rebuild(); !r) {
        std::fprintf(stderr, "[terrain] %s\n", r.error().message.c_str());
        return false;
    }
    return true;
}

bool TerrainTextures::wait() {
    recheck();
    for (auto& [name, entry] : sets_) {
        if (entry.pending.valid()) entry.pending.wait();
    }
    return poll();
}

std::expected<void, core::Error> TerrainTextures::rebuild() {
    std::vector<const asset::TextureData*> albedo;
    std::vector<const asset::TextureData*> normal;
    std::vector<const asset::TextureData*> packed;
    std::map<std::string, int, std::less<>> slices;
    for (const auto& [name, entry] : sets_) {
        if (!entry.loaded) continue;
        const SetTextures& t = *entry.loaded;
        if (!albedo.empty() && (!same_layout(*albedo[0], t.albedo) ||
                                !same_layout(*normal[0], t.normal) ||
                                !same_layout(*packed[0], t.packed))) {
            std::fprintf(stderr,
                         "[terrain] texture set \"%s\" differs in size / format / mips from "
                         "the others; left untextured (cook every set at the same size)\n",
                         name.c_str());
            continue;
        }
        slices[name] = static_cast<int>(albedo.size());
        albedo.push_back(&t.albedo);
        normal.push_back(&t.normal);
        packed.push_back(&t.packed);
    }
    if (albedo.empty()) {
        slices_.clear();
        return {};
    }
    auto a = asset::upload_texture_array(albedo, *allocator_, transfer_);
    if (!a) return fail("albedo array: " + a.error().message);
    auto n = asset::upload_texture_array(normal, *allocator_, transfer_);
    if (!n) return fail("normal array: " + n.error().message);
    auto p = asset::upload_texture_array(packed, *allocator_, transfer_);
    if (!p) return fail("packed array: " + p.error().message);
    Arrays old{std::move(albedo_), std::move(normal_), std::move(packed_)};
    retired_.emplace_back(k_retire_frames, std::move(old));
    albedo_ = std::move(*a);
    normal_ = std::move(*n);
    packed_ = std::move(*p);
    layers_ = albedo_.layers;
    mip_levels_ = albedo_.mip_levels;
    slices_ = std::move(slices);
    return {};
}

int TerrainTextures::slice_of(const std::string& set) const {
    const auto it = slices_.find(set);
    return it != slices_.end() ? it->second : -1;
}

} // namespace engine::renderer
