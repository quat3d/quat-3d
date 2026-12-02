// External buffer and image files of a glTF, read under a confinement root
// (#363). fastgltf's Options::LoadExternalBuffers / LoadExternalImages open
// `directory / uri` as written, so a file could name `../../anything` or an
// absolute path; parse_gltf() parses without them and this pass loads each
// local file itself, after resolving and confining it.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

#include <fastgltf/types.hpp>

#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "scene/gltf/gltf_io.hpp"

namespace engine::scene::gltf_detail {

namespace {

namespace fs = std::filesystem;

// Reads one confined external file into an Array source, counting its size
// against the asset's running total.
[[nodiscard]] std::expected<fastgltf::sources::Array, core::Error>
read_external(const fastgltf::sources::URI& source, const fs::path& base_dir,
              const fs::path& uri_root, const std::string& where, std::uint64_t& total) {
    const std::string written(source.uri.path()); // percent-decoded by fastgltf
    const std::string what = where + " uri '" + written + "'";
    if (written.empty()) return fail(what + ": empty path");
    const fs::path p = core::path_from_utf8(written);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        return fail(what + ": absolute paths are not allowed; reference the file relative to "
                           "the glTF");
    }
    std::error_code ec;
    const fs::path full = fs::absolute(base_dir / p, ec).lexically_normal();
    if (ec) return fail(what + ": cannot resolve (" + ec.message() + ")");
    auto confined = core::resolve_project_path(uri_root, core::path_to_utf8(full));
    if (!confined) {
        return fail(what + ": the file must lie inside '" + core::path_to_utf8(uri_root) +
                    "' (" + confined.error().message + ")");
    }
    const fs::file_status st = fs::status(confined->absolute, ec); // follows links (confined)
    if (!fs::exists(st)) return fail(what + ": no such file");
    if (!fs::is_regular_file(st)) return fail(what + ": not a regular file");
    const std::uintmax_t size = fs::file_size(confined->absolute, ec);
    if (ec) return fail(what + ": cannot read its size (" + ec.message() + ")");
    if (size > k_max_external_file_bytes) {
        return fail(what + ": " + std::to_string(size) + " bytes, over the " +
                    std::to_string(k_max_external_file_bytes) + "-byte limit for one file");
    }
    if (size > k_max_external_total_bytes - total) {
        return fail(what + ": the glTF's external files exceed " +
                    std::to_string(k_max_external_total_bytes) + " bytes together");
    }
    total += size;
    fastgltf::StaticVector<std::byte> bytes(static_cast<std::size_t>(size));
    std::ifstream in(confined->absolute, std::ios::binary);
    if (!in) return fail(what + ": cannot open");
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (static_cast<std::uintmax_t>(in.gcount()) != size) return fail(what + ": short read");
    return fastgltf::sources::Array{std::move(bytes), source.mimeType};
}

// Replaces `data` when it names a local file; data: URIs were decoded by the
// parser, and other schemes (http/https) stay unloaded, as before.
[[nodiscard]] std::expected<void, core::Error>
load_source(fastgltf::DataSource& data, const fs::path& base_dir, const fs::path& uri_root,
            const std::string& where, std::uint64_t& total) {
    const auto* uri = std::get_if<fastgltf::sources::URI>(&data);
    if (uri == nullptr || !uri->uri.isLocalPath()) return {};
    if (uri->fileByteOffset != 0) return fail(where + ": file byte offsets are not supported");
    auto loaded = read_external(*uri, base_dir, uri_root, where, total);
    if (!loaded) return std::unexpected(loaded.error());
    data = std::move(*loaded);
    return {};
}

} // namespace

std::expected<void, core::Error> load_external_sources(fastgltf::Asset& asset,
                                                       const std::filesystem::path& base_dir,
                                                       const std::filesystem::path& uri_root) {
    // An empty folder is the working directory (a glTF read from memory).
    const fs::path dir = base_dir.empty() ? fs::path(".") : base_dir;
    const fs::path& root = uri_root.empty() ? dir : uri_root;
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < asset.buffers.size(); ++i) {
        if (auto ok = load_source(asset.buffers[i].data, dir, root,
                                  "glTF buffers[" + std::to_string(i) + "]", total);
            !ok) {
            return ok;
        }
    }
    for (std::size_t i = 0; i < asset.images.size(); ++i) {
        if (auto ok = load_source(asset.images[i].data, dir, root,
                                  "glTF images[" + std::to_string(i) + "]", total);
            !ok) {
            return ok;
        }
    }
    return {};
}

} // namespace engine::scene::gltf_detail
