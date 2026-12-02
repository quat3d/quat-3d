// asset.read_text / asset.write_text (issue #335): the project's data files
// under assets/data/ (balance tables, dialogue, level lists) that scripts read
// with require or the file API. Writes are confined to that folder, limited to
// text formats and 1 MiB, JSON is checked to parse, and the file is replaced
// atomically (written beside it, then renamed over it).

#include <algorithm>
#include <array>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include <nlohmann/json.hpp>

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
};

// `path` (required) as a data file: under assets/data/, with a text extension.
[[nodiscard]] std::expected<DataPath, RpcError> data_path(const Context& ctx, core::JsonFields& f) {
    std::string relative;
    auto abs = project_path(ctx, f, "path", relative);
    if (!abs) return std::unexpected(abs.error());
    const std::filesystem::path data = ctx.services.project_root() / core::path_from_utf8(std::string(k_data_root));
    if (core::relative_inside(data, *abs).empty() || relative == k_data_root) {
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
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p->absolute, ec)) {
        return rpc_fail(rpc_code::not_found, "path: no data file '" + p->relative +
                                                 "' (asset.list lists the project's files)");
    }
    const std::uintmax_t size = std::filesystem::file_size(p->absolute, ec);
    if (ec || size > k_max_text) {
        return rpc_fail(rpc_code::failed, "path: '" + p->relative + "' is larger than 1 MiB");
    }
    std::ifstream in(p->absolute, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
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
    std::error_code ec;
    const bool existed = std::filesystem::exists(p->absolute, ec);
    std::filesystem::create_directories(p->absolute.parent_path(), ec);
    if (ec) return rpc_fail(rpc_code::failed, "could not create the folder for '" + p->relative + "'");
    std::filesystem::path tmp = p->absolute;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out) return rpc_fail(rpc_code::failed, "could not write '" + p->relative + "'");
    }
    std::filesystem::rename(tmp, p->absolute, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return rpc_fail(rpc_code::failed, "could not replace '" + p->relative + "'");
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
