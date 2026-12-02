// External buffer and image files of a glTF, read under a confinement root
// (#363). fastgltf's Options::LoadExternalBuffers / LoadExternalImages open
// `directory / uri` as written, so a file could name `../../anything` or an
// absolute path; parse_gltf() parses without them and this pass loads each
// local file itself, after resolving and confining it.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

#include <fastgltf/types.hpp>

#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "scene/gltf/gltf_io.hpp"

namespace engine::scene::gltf_detail {

namespace {

namespace fs = std::filesystem;

// A confinement root and how it was chosen (for the error message).
struct Root {
    fs::path    path;
    std::string why;
};

// The root when the caller gives none: the game project the glTF lives in
// (the nearest folder at or above it holding game.json, project::
// k_game_project_file), so a pack laid out as models/x.gltf ->
// ../Textures/x.png loads as the runtime loads it; outside a project, the
// glTF's own folder. No looser heuristic (an `assets` folder name, the
// working directory): a glTF in ~/assets/ must not reach ~/.ssh.
[[nodiscard]] Root default_root(const fs::path& dir) {
    std::error_code ec;
    const fs::path abs = fs::absolute(dir, ec).lexically_normal();
    if (!ec) {
        for (fs::path p = abs; !p.empty(); p = p.parent_path()) {
            if (fs::is_regular_file(p / "game.json", ec)) {
                return {p, "the game project holding the glTF (its game.json)"};
            }
            if (p == p.parent_path()) break;
        }
    }
    return {dir, "the glTF's own folder, as no game.json is above it; pass the project root "
                 "(quat-cook --asset-root) to allow files elsewhere in a project"};
}

// Reads one confined external file into an Array source, counting its size
// against the asset's running total.
[[nodiscard]] std::expected<fastgltf::sources::Array, core::Error>
read_external(const fastgltf::sources::URI& source, const fs::path& base_dir, const Root& root,
              const std::string& where, std::uint64_t& total) {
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
    auto confined = core::resolve_project_path(root.path, core::path_to_utf8(full));
    if (!confined) {
        return fail(what + ": " + confined.error().message + "; the file must lie inside '" +
                    core::path_to_utf8(root.path) + "' (" + root.why + ")");
    }
    // Read by walking from the root (#385): the file opened is the one
    // confined, whatever is swapped on the path meanwhile.
    const std::uint64_t room = k_max_external_total_bytes - total;
    auto read = core::read_confined(root.path, core::path_to_generic_utf8(confined->relative),
                                    std::min(k_max_external_file_bytes, room));
    if (!read) {
        using Kind = core::ConfinedError::Kind;
        switch (read.error().kind) {
        case Kind::not_found:
            return fail(what + ": no such file");
        case Kind::not_regular:
            return fail(what + ": not a regular file");
        case Kind::too_large:
            if (room < k_max_external_file_bytes) {
                return fail(what + ": the glTF's external files exceed " +
                            std::to_string(k_max_external_total_bytes) + " bytes together");
            }
            return fail(what + ": " + read.error().message + " for one file");
        default:
            return fail(what + ": " + read.error().message + "; the file must lie inside '" +
                        core::path_to_utf8(root.path) + "' (" + root.why + ")");
        }
    }
    total += read->size();
    fastgltf::StaticVector<std::byte> bytes(read->size());
    std::copy(read->begin(), read->end(), bytes.begin());
    return fastgltf::sources::Array{std::move(bytes), source.mimeType};
}

// Replaces `data` when it names a local file; data: URIs were decoded by the
// parser, and other schemes (http/https) stay unloaded, as before.
// `root_for` gives the confinement root (looked up on first use).
template <typename RootFor>
[[nodiscard]] std::expected<void, core::Error>
load_source(fastgltf::DataSource& data, const fs::path& base_dir, const RootFor& root_for,
            const std::string& where, std::uint64_t& total) {
    const auto* uri = std::get_if<fastgltf::sources::URI>(&data);
    if (uri == nullptr) return {};
    // fastgltf reads a Windows drive path ("C:/x.bin") as a one-letter
    // scheme: never loaded, but refused here so the error says why.
    if (const std::string_view scheme = uri->uri.scheme();
        scheme.size() == 1 && std::isalpha(static_cast<unsigned char>(scheme[0])) != 0) {
        return fail(where + " uri '" + std::string(scheme) + ":" + std::string(uri->uri.path()) +
                    "': absolute paths are not allowed; reference the file relative to the glTF");
    }
    if (!uri->uri.isLocalPath()) return {};
    if (uri->fileByteOffset != 0) return fail(where + ": file byte offsets are not supported");
    auto loaded = read_external(*uri, base_dir, root_for(), where, total);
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
    // Found lazily: a glTF with no external files never walks the tree.
    std::optional<Root> root;
    const auto root_for = [&]() -> const Root& {
        if (!root) root = uri_root.empty() ? default_root(dir) : Root{uri_root, "the project root"};
        return *root;
    };
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < asset.buffers.size(); ++i) {
        if (auto ok = load_source(asset.buffers[i].data, dir, root_for,
                                  "glTF buffers[" + std::to_string(i) + "]", total);
            !ok) {
            return ok;
        }
    }
    for (std::size_t i = 0; i < asset.images.size(); ++i) {
        if (auto ok = load_source(asset.images[i].data, dir, root_for,
                                  "glTF images[" + std::to_string(i) + "]", total);
            !ok) {
            return ok;
        }
    }
    return {};
}

std::expected<fastgltf::GltfDataBuffer, core::Error> read_gltf_file(const fs::path& file,
                                                                    const fs::path& root) {
    const std::string name = core::path_to_utf8(file);
    if (root.empty()) {
        auto data = fastgltf::GltfDataBuffer::FromPath(file);
        if (data.error() != fastgltf::Error::None) {
            return fail("fastgltf: could not read '" + name + "': " +
                        std::string(fastgltf::getErrorMessage(data.error())));
        }
        return std::move(data.get());
    }
    auto confined = core::resolve_project_path(root, name);
    if (!confined) return fail("glTF '" + name + "': " + confined.error().message);
    auto bytes = core::read_confined(root, core::path_to_generic_utf8(confined->relative),
                                     k_max_external_file_bytes);
    if (!bytes) return fail("glTF '" + name + "': " + bytes.error().message);
    auto data = fastgltf::GltfDataBuffer::FromBytes(bytes->data(), bytes->size());
    if (data.error() != fastgltf::Error::None) {
        return fail("fastgltf: could not read '" + name + "': " +
                    std::string(fastgltf::getErrorMessage(data.error())));
    }
    return std::move(data.get());
}

} // namespace engine::scene::gltf_detail
