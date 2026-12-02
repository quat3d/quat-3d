// asset.read_text / asset.write_text (issue #335): the project's data files
// under assets/data/ (balance tables, dialogue, level lists) that scripts read
// with require or the file API. Writes are confined to that folder, limited to
// text formats and 1 MiB, JSON is checked to parse, and the file is replaced
// durably through core::write_confined (#385: walked from the root, never
// re-opened by a checked name). Writes go to the open game only, and
// the assets/data/ check runs on the resolved path, so a symlink inside the
// project cannot point a write elsewhere.

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include <nlohmann/json.hpp>

#include "engine/core/confined_file.hpp"
#include "engine/core/path_confine.hpp"
#include "engine/core/utf8_path.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::string_view k_data_root = "assets/data";
constexpr std::size_t      k_max_text = 1U << 20;
constexpr std::array<std::string_view, 4> k_extensions = {".json", ".txt", ".csv", ".md"};

struct DataPath {
    std::filesystem::path absolute;
    std::string           relative; // as reported back: "assets/data/..."

    // Below assets/data/ (what the confined walk takes, #385/#434).
    [[nodiscard]] std::string_view in_data() const {
        return std::string_view(relative).substr(k_data_root.size() + 1);
    }
};

// Whether `file` resolves (symlinks followed, as far as it exists) to a path
// under <resolved root>/assets/data, the folder itself not counting.
[[nodiscard]] bool resolves_inside_data(const std::filesystem::path& root, const std::filesystem::path& file) {
    std::error_code ec;
    const std::filesystem::path canon_root = std::filesystem::weakly_canonical(root, ec);
    if (ec) return false;
    const std::filesystem::path canon = std::filesystem::weakly_canonical(file, ec);
    if (ec) return false;
    return !core::relative_inside(canon_root / core::path_from_utf8(std::string(k_data_root)), canon).empty();
}

// `path` (required) as a data file: under assets/data/, with a text extension.
[[nodiscard]] std::expected<DataPath, RpcError> data_path(const Context& ctx, core::JsonFields& f) {
    std::string relative;
    auto abs = project_path(ctx, f, "path", relative);
    if (!abs) return std::unexpected(abs.error());
    const std::filesystem::path root = ctx.services.project_root();
    const std::filesystem::path data = root / core::path_from_utf8(std::string(k_data_root));
    if (core::relative_inside(data, *abs).empty() || relative == k_data_root ||
        !resolves_inside_data(root, *abs)) {
        return bad_params("path: '" + relative + "' is outside " + std::string(k_data_root) +
                          "/ (data files live there, e.g. \"assets/data/units.json\")");
    }
    const std::string ext = core::path_to_utf8(abs->extension());
    if (std::ranges::find(k_extensions, ext) == k_extensions.end()) {
        return bad_params("path: data files are .json, .txt, .csv or .md (got '" + ext + "')");
    }
    return DataPath{*abs, relative};
}

RpcResult asset_read_text(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    auto p = data_path(ctx, f);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!p) return std::unexpected(p.error());
    // Opened by walking from the project root (#385): nothing re-opens the
    // path data_path checked.
    // The boundary is assets/data/ itself: reached by a confined walk from
    // the project root, then everything below it is confined to it (#434),
    // so a folder under it swapped for a link to elsewhere in the project
    // cannot reach game.json or actions.json.
    auto bytes = core::read_confined(core::ConfinedRoot{ctx.services.project_root(), std::string(k_data_root)},
                                     p->in_data(), k_max_text);
    if (!bytes) {
        using Kind = core::ConfinedError::Kind;
        switch (bytes.error().kind) {
        case Kind::not_found:
        case Kind::not_regular:
            return rpc_fail(rpc_code::not_found, "path: no data file '" + p->relative +
                                                     "' (asset.list lists the project's files)");
        case Kind::too_large:
            return rpc_fail(rpc_code::failed, "path: '" + p->relative + "' is larger than 1 MiB");
        default:
            return rpc_fail(rpc_code::failed, "path: '" + p->relative + "': " + bytes.error().message);
        }
    }
    std::string text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    return Json{{"path", p->relative}, {"bytes", text.size()}, {"text", std::move(text)}};
}

RpcResult asset_write_text(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    auto p = data_path(ctx, f);
    std::string text;
    if (!f.has("text")) f.fail("text", "required (the file's whole content)");
    f.string("text", text, k_max_text);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!p) return std::unexpected(p.error());
    if (p->absolute.extension() == ".json") {
        const Json doc = Json::parse(text, nullptr, /*allow_exceptions=*/false);
        if (doc.is_discarded()) {
            return bad_params("text: not valid JSON, and '" + p->relative + "' is a .json file");
        }
    }
    // Writes land in the open game only; data_path confined the path to
    // project_root(), which is the game's folder while one is open.
    auto game = open_game_root(ctx);
    if (!game) return std::unexpected(game.error());
    std::error_code ec;
    const bool existed = std::filesystem::exists(p->absolute, ec);
    const auto* data = reinterpret_cast<const std::byte*>(text.data());
    if (auto ok = core::write_confined(core::ConfinedRoot{*game, std::string(k_data_root)}, p->in_data(),
                                       std::span<const std::byte>(data, text.size()));
        !ok) {
        if (ok.error().kind == core::ConfinedError::Kind::escapes) {
            return bad_params("path: '" + p->relative + "' resolves outside " + std::string(k_data_root) + "/");
        }
        return rpc_fail(rpc_code::failed, "could not write '" + p->relative + "': " + ok.error().message);
    }
    return Json{{"path", p->relative}, {"bytes", text.size()}, {"created", !existed}};
}

} // namespace

void register_data_file_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("asset.read_text",
                      "Read a data file under assets/data/ (.json, .txt, .csv, .md; at most "
                      "1 MiB): {path} -> {path, bytes, text}.",
                      [ctx](const Json& p) { return asset_read_text(*ctx, p); });
    server.add_method("asset.write_text",
                      "Create or replace a data file under assets/data/ (.json is checked to parse; "
                      "at most 1 MiB): {path, text} -> {path, bytes, created}.",
                      [ctx](const Json& p) { return asset_write_text(*ctx, p); });
}

} // namespace engine::remote::world
