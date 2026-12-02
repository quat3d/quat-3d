// project.set (issue #335): edit the open game's game.json over remote. The
// change is merged into the current project, validated exactly as the
// loader validates the file (parse_game_project, then the engine range and
// every path on disk: check_game_project), written atomically, and handed to
// the application (services.game_project_updated).

#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include <nlohmann/json.hpp>

#include "engine/project/game_project.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::string_view k_game_file = "game.json";

[[nodiscard]] std::expected<void, RpcError> write_atomically(const std::filesystem::path& file,
                                                             const std::string& text) {
    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out) return rpc_fail(rpc_code::failed, "could not write game.json");
    }
    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return rpc_fail(rpc_code::failed, "could not replace game.json");
    }
    return {};
}

// {name?, id?, version?, start_scene?, icon?, content?, window?, ...}: a JSON
// merge patch on game.json (null removes an optional field, e.g. icon).
RpcResult project_set(Context& ctx, const Json& params) {
    if (!params.is_object() || params.empty()) {
        return bad_params("expected the game.json fields to change, e.g. {\"version\": \"1.1.0\"} "
                          "(project.info shows the current ones)");
    }
    if (params.contains("format")) {
        return bad_params("format: set by the engine (it follows the fields the project uses)");
    }
    if (!ctx.services.game_project || !ctx.services.game_project_updated) {
        return unavailable("game project editing");
    }
    const auto game = ctx.services.game_project();
    if (!game) {
        return rpc_fail(rpc_code::failed,
                        "no game project is open; start the engine with QUAT_GAME=<project dir>");
    }
    Json doc = project::game_project_json(game->project);
    doc.merge_patch(params);
    // The oldest format that holds the edit: format 2's keys need 2 (the
    // canonical file below keeps it).
    for (const char* key : {"modules", "mcp", "engine"}) {
        if (doc.contains(key) && doc["format"].is_number_integer() && doc["format"].get<int>() < 2) {
            doc["format"] = 2;
        }
    }
    auto edited = project::parse_game_project(doc);
    if (!edited) return bad_params(edited.error().message);
    if (auto ok = project::check_game_project(*edited, game->root); !ok) {
        return bad_params(ok.error().message);
    }
    const Json canonical = project::game_project_json(*edited);
    if (auto ok = write_atomically(game->root / std::string(k_game_file), canonical.dump(2) + "\n");
        !ok) {
        return std::unexpected(ok.error());
    }
    ctx.services.game_project_updated(*edited);
    Json changed = Json::array();
    for (const auto& [key, value] : params.items()) changed.push_back(key);
    return Json{{"game", canonical}, {"changed", std::move(changed)}};
}

} // namespace

void register_project_edit_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("project.set",
                      "Edit the open game's game.json: a merge patch of its fields {name?, id?, "
                      "version?, start_scene?, icon?, content?, window?, debug_free_camera?, "
                      "modules?, mcp?, engine?} (null removes an optional one), validated as the "
                      "loader does -> {game, changed}.",
                      [ctx](const Json& p) { return project_set(*ctx, p); });
}

} // namespace engine::remote::world
