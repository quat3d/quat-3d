// input.define / input.remove (issue #335): author the project's action map,
// assets/input/actions.json, over remote. Each edit is validated as a whole
// map (the project's entries merged over the engine defaults, as the
// application loads it) before the file is written, and the live action map
// switches to the result; players' rebinds of actions that still exist are
// kept (Actions::set_map).

#include <fstream>
#include <string>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "engine/core/utf8_path.hpp"
#include "engine/input/action_map.hpp"
#include "engine/input/actions.hpp"
#include "engine/project/game_project.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::uintmax_t k_max_map_bytes = 1U << 20;

[[nodiscard]] std::filesystem::path map_file(const Context& ctx) {
    return ctx.services.project_root() /
           core::path_from_utf8(std::string(project::k_input_action_map_file));
}

// The project's own entries (not merged with the defaults): the file's
// document, or an empty map when there is none yet.
[[nodiscard]] std::expected<Json, RpcError> read_project_map(const std::filesystem::path& file) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        return Json{{"contexts", Json::array()}, {"actions", Json::array()}};
    }
    const std::uintmax_t size = std::filesystem::file_size(file, ec);
    if (ec || size > k_max_map_bytes) {
        return rpc_fail(rpc_code::failed, std::string(project::k_input_action_map_file) +
                                              ": unreadable or larger than 1 MiB");
    }
    std::ifstream in(file, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Json doc = Json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded() || !doc.is_object()) {
        return rpc_fail(rpc_code::failed, std::string(project::k_input_action_map_file) +
                                              " is not a JSON object; fix or delete it first");
    }
    if (auto ok = input::parse_action_map(doc); !ok) {
        return rpc_fail(rpc_code::failed, std::string(project::k_input_action_map_file) +
                                              " is invalid (" + ok.error().message +
                                              "); fix or delete it first");
    }
    for (const char* key : {"contexts", "actions"}) {
        if (!doc.contains(key)) doc[key] = Json::array();
    }
    return doc;
}

// An entry's name ("" when it has none or it is not a string).
[[nodiscard]] std::string entry_name(const Json& e) {
    if (!e.is_object()) return {};
    const auto it = e.find("name");
    return it != e.end() && it->is_string() ? it->get<std::string>() : std::string();
}

// Replaces the entry of `list` named like `entry`, or appends it; whether it
// replaced one.
bool upsert(Json& list, const Json& entry) {
    for (Json& e : list) {
        if (entry_name(e) == entry_name(entry)) {
            e = entry;
            return true;
        }
    }
    list.push_back(entry);
    return false;
}

// Erases the entry of `list` named `name`; whether there was one.
bool erase_named(Json& list, const std::string& name) {
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (entry_name(*it) == name) {
            list.erase(it);
            return true;
        }
    }
    return false;
}

// Validates `doc` as the project's map, merges it over the defaults, checks
// every action's context exists, writes the file and switches the live map.
[[nodiscard]] std::expected<Json, RpcError> commit(Context& ctx, const std::filesystem::path& file,
                                                   const Json& doc) {
    auto project_map = input::parse_action_map(doc);
    if (!project_map) return bad_params(project_map.error().message);
    input::ActionMap merged = input::default_action_map();
    if (auto ok = input::merge_action_map(merged, *project_map); !ok) {
        return bad_params(ok.error().message);
    }
    for (const input::ActionDesc& a : merged.actions) {
        if (merged.find_context(a.context) < 0) {
            return bad_params("action '" + a.name + "': context '" + a.context +
                              "' is not defined (define it with input.define {context: {name}})");
        }
    }
    const Json canonical = input::action_map_json(*project_map);
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    const std::filesystem::path tmp = file.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << canonical.dump(2) << '\n';
        if (!out) {
            return rpc_fail(rpc_code::failed,
                            "could not write " + std::string(project::k_input_action_map_file));
        }
    }
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        return rpc_fail(rpc_code::failed, "could not replace " +
                                              std::string(project::k_input_action_map_file) + ": " +
                                              ec.message());
    }
    const std::size_t actions = merged.actions.size();
    const std::size_t contexts = merged.contexts.size();
    ctx.services.actions->set_map(std::move(merged));
    return Json{{"file", std::string(project::k_input_action_map_file)},
                {"actions", actions},
                {"contexts", contexts}};
}

[[nodiscard]] std::expected<void, RpcError> require_services(const Context& ctx) {
    if (ctx.services.actions == nullptr) return unavailable("input actions");
    if (!ctx.services.project_root) return unavailable("project file access");
    return {};
}

// {action?: {...}, context?: {...}}: entries in the actions.json format.
RpcResult input_define(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    const Json* action = f.raw("action");
    const Json* context = f.raw("context");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (auto ok = require_services(ctx); !ok) return std::unexpected(ok.error());
    if (action == nullptr && context == nullptr) {
        return bad_params("give `action` ({name, type?, context?, bindings?, trigger?, ...}) "
                          "and/or `context` ({name, active?, exclusive?, consume?})");
    }
    for (const auto& [key, entry] : {std::pair{"action", action}, std::pair{"context", context}}) {
        if (entry == nullptr) continue;
        if (entry_name(*entry).empty()) {
            return bad_params(std::string(key) + ": expected an object with a string `name`");
        }
    }
    const std::filesystem::path file = map_file(ctx);
    auto doc = read_project_map(file);
    if (!doc) return std::unexpected(doc.error());
    Json out = Json::object();
    if (context != nullptr) {
        out["context"] = {{"name", entry_name(*context)},
                          {"replaced", upsert((*doc)["contexts"], *context)}};
    }
    if (action != nullptr) {
        out["action"] = {{"name", entry_name(*action)},
                         {"replaced", upsert((*doc)["actions"], *action)}};
    }
    auto done = commit(ctx, file, *doc);
    if (!done) return std::unexpected(done.error());
    out.update(*done);
    return out;
}

// {action?: name, context?: name}: removes the project's entry (a default
// action or context it overrode comes back).
RpcResult input_remove(Context& ctx, const Json& params) {
    core::JsonFields f(params, "");
    std::string action;
    std::string context;
    f.string("action", action, 64).string("context", context, 64);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (auto ok = require_services(ctx); !ok) return std::unexpected(ok.error());
    if (action.empty() && context.empty()) {
        return bad_params("give `action` and/or `context` (a name in the project's actions.json)");
    }
    const std::filesystem::path file = map_file(ctx);
    auto doc = read_project_map(file);
    if (!doc) return std::unexpected(doc.error());
    const input::ActionMap defaults = input::default_action_map();
    if (!action.empty() && !erase_named((*doc)["actions"], action)) {
        return bad_params("action: '" + action + "' is not in " +
                          std::string(project::k_input_action_map_file) +
                          (defaults.find_action(action) >= 0 ? " (it is an engine default action)"
                                                             : ""));
    }
    if (!context.empty()) {
        if (!erase_named((*doc)["contexts"], context)) {
            return bad_params("context: '" + context + "' is not in " +
                              std::string(project::k_input_action_map_file) +
                              (defaults.find_context(context) >= 0 ? " (it is an engine default context)"
                                                                   : ""));
        }
    }
    auto done = commit(ctx, file, *doc);
    if (!done) return std::unexpected(done.error());
    Json out = *done;
    if (!action.empty()) out["removed_action"] = action;
    if (!context.empty()) out["removed_context"] = context;
    return out;
}

} // namespace

void register_input_define_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("input.define",
                      "Add or replace an action and/or context in the project's "
                      "assets/input/actions.json: {action?: {name, type?, context?, bindings?, "
                      "trigger?, modifiers?, press_point?}, context?: {name, active?, exclusive?, "
                      "consume?}} -> {action?, context?, file, actions, contexts}.",
                      [ctx](const Json& p) { return input_define(*ctx, p); });
    server.add_method("input.remove",
                      "Remove an action and/or context from the project's actions.json: "
                      "{action?, context?} -> {removed_action?, removed_context?, file, actions, "
                      "contexts}.",
                      [ctx](const Json& p) { return input_remove(*ctx, p); });
}

} // namespace engine::remote::world
