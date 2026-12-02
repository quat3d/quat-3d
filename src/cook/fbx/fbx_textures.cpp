// Texture lookup for the FBX converter (#338). FBX files name their textures
// by the path on the artist's machine ("C:\Users\...\Textures\rock_d.tga")
// plus a path relative to the FBX file; packs move the files around. The
// lookup tries the relative path, then the file name anywhere under the
// texture root, and never reads outside that root (paths in the file are
// untrusted). A file is used only when its fully resolved path (every
// symbolic link along the way followed) is still inside the resolved root, so
// a linked directory or file below the root cannot lead out of it.

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

#include <ufbx.h>

#include "cook/fbx/internal.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"

namespace engine::cook::fbx_detail {

namespace fs = std::filesystem;

namespace {

[[nodiscard]] std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

[[nodiscard]] std::string to_string(const ufbx_string& s) { return {s.data, s.length}; }

// The last component of a path written with either separator.
[[nodiscard]] std::string base_name(std::string_view path) {
    const std::size_t cut = path.find_last_of("/\\");
    return std::string(cut == std::string_view::npos ? path : path.substr(cut + 1));
}

[[nodiscard]] std::string extension_of(std::string_view name) {
    const std::size_t dot = name.rfind('.');
    return dot == std::string_view::npos ? std::string{} : lower(std::string(name.substr(dot + 1)));
}

// RFC 3986 percent-encoding of a relative URI path ('/' kept).
[[nodiscard]] std::string uri_encode(std::string_view path) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (const char ch : path) {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
            out += ch;
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// `p` when, resolved (all links followed), it is a regular file inside the
// resolved root, else nothing (the engine's one confinement rule,
// core::resolve_project_path). The unresolved path is returned so URIs stay
// relative to the output directory as the caller spelled it.
[[nodiscard]] std::optional<fs::path> resolve_inside(const fs::path& resolved_root, const fs::path& p) {
    if (resolved_root.empty()) return std::nullopt;
    const auto confined = core::resolve_project_path(resolved_root, core::path_to_utf8(p));
    std::error_code ec;
    if (!confined || !fs::is_regular_file(confined->absolute, ec) || ec) return std::nullopt;
    return p;
}

} // namespace

TextureResolver::TextureResolver(const fs::path& fbx_dir, const fs::path& texture_root,
                                 const fs::path& output_dir, const FbxLimits& limits)
    : fbx_dir_(fs::absolute(fbx_dir).lexically_normal()),
      root_(fs::absolute(texture_root).lexically_normal()),
      output_dir_(fs::absolute(output_dir).lexically_normal()), limits_(limits) {
    std::error_code ec;
    resolved_root_ = fs::canonical(root_, ec);
    if (ec) resolved_root_.clear(); // no root: nothing resolves inside it
}

void TextureResolver::index_root() {
    indexed_ = true;
    std::error_code ec;
    fs::recursive_directory_iterator it(root_, fs::directory_options::none, ec);
    std::uint32_t seen = 0;
    for (const fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec)) {
        if (++seen > limits_.max_indexed_files) break;
        if (!it->is_regular_file(ec) || it->is_symlink(ec)) continue;
        by_name_[lower(core::path_to_utf8(it->path().filename()))].push_back(it->path());
    }
    for (auto& [name, files] : by_name_) std::sort(files.begin(), files.end());
}

std::optional<fs::path> TextureResolver::find_file(const ufbx_texture& texture) {
    // The path relative to the FBX file, when it stays inside the root.
    const std::string rel = to_string(texture.relative_filename);
    if (!rel.empty()) {
        std::string generic = rel;
        std::replace(generic.begin(), generic.end(), '\\', '/');
        const fs::path candidate = (fbx_dir_ / core::path_from_utf8(generic)).lexically_normal();
        if (!core::relative_inside(root_, candidate).empty()) {
            if (auto real = resolve_inside(resolved_root_, candidate)) return real;
        }
    }
    // Otherwise the file name, anywhere under the root: next to the FBX file
    // first, then the first match in path order.
    std::string name = base_name(to_string(texture.filename));
    if (name.empty()) name = base_name(rel);
    if (name.empty()) return std::nullopt;
    if (!indexed_) index_root();
    const auto hit = by_name_.find(lower(name));
    if (hit == by_name_.end()) return std::nullopt;
    // The index skips links, but a directory on the way may be one: check
    // every hit the same way.
    for (const fs::path& p : hit->second) {
        if (p.parent_path() != fbx_dir_) continue;
        if (auto real = resolve_inside(resolved_root_, p)) return real;
    }
    for (const fs::path& p : hit->second) {
        if (auto real = resolve_inside(resolved_root_, p)) return real;
    }
    return std::nullopt;
}

std::expected<const TextureSource*, std::string> TextureResolver::resolve(const ufbx_texture& texture) {
    if (const auto c = cache_.find(texture.typed_id); c != cache_.end()) return c->second.get();
    if (const auto e = errors_.find(texture.typed_id); e != errors_.end()) {
        return std::unexpected(e->second);
    }
    const auto remember_error = [&](std::string why) -> std::expected<const TextureSource*, std::string> {
        ++missing;
        errors_[texture.typed_id] = why;
        return std::unexpected(std::move(why));
    };
    const std::string label = [&] {
        std::string n = base_name(to_string(texture.filename));
        if (n.empty()) n = base_name(to_string(texture.relative_filename));
        if (n.empty()) n = to_string(texture.name);
        return n.empty() ? std::string("(unnamed texture)") : n;
    }();
    if (texture.type != UFBX_TEXTURE_FILE) {
        return remember_error("texture '" + label + "' is a layered, procedural or shader texture");
    }

    auto src = std::make_unique<TextureSource>();
    src->label = label;
    if (texture.content.size > 0) {
        if (texture.content.size > limits_.max_texture_bytes) {
            return remember_error("embedded texture '" + label + "' is over the " +
                                  std::to_string(limits_.max_texture_bytes >> 20) + " MiB limit");
        }
        const auto* b = static_cast<const std::byte*>(texture.content.data);
        src->bytes.assign(b, b + texture.content.size);
        src->format = sniff_image(src->bytes, extension_of(label));
        ++embedded;
    } else {
        const std::optional<fs::path> file = find_file(texture);
        if (!file) {
            return remember_error("texture '" + label + "' is not embedded and was not found under '" +
                                  core::path_to_utf8(root_) + "'");
        }
        std::error_code ec;
        const std::uintmax_t size = fs::file_size(*file, ec);
        if (ec || size > limits_.max_texture_bytes) {
            return remember_error("texture '" + core::path_to_utf8(*file) + "' is unreadable or over the " +
                                  std::to_string(limits_.max_texture_bytes >> 20) + " MiB limit");
        }
        std::ifstream in(*file, std::ios::binary);
        src->bytes.resize(static_cast<std::size_t>(size));
        in.read(reinterpret_cast<char*>(src->bytes.data()), static_cast<std::streamsize>(size));
        if (!in && size > 0) return remember_error("cannot read texture '" + core::path_to_utf8(*file) + "'");
        src->label = core::path_to_utf8(file->filename());
        src->format = sniff_image(src->bytes, extension_of(src->label));
        if (src->format == "png" || src->format == "jpeg") {
            const fs::path rel = file->lexically_relative(output_dir_);
            if (!rel.empty()) src->uri = uri_encode(core::path_to_generic_utf8(rel));
        }
        ++external;
    }
    const TextureSource* out = src.get();
    cache_[texture.typed_id] = std::move(src);
    return out;
}

} // namespace engine::cook::fbx_detail
