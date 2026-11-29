#pragma once

// Lua modules from native code (ROADMAP G17.1): a game module offers Lua
// scripts a table of functions, reached with require("<name>"). The binding
// is Lua-free: arguments arrive as one JSON array (every Lua argument
// converted as the codec converts tables), the result goes back as a Lua
// value, and an error becomes a Lua error with the message. Scripts stay in
// the sandbox: a module function is called with the script's instruction and
// memory budget, like the engine's own bindings.
//
// A function receives the game's SystemContext (engine/game/module.hpp): the
// scene the calling script runs in, its registry and the module services, as
// systems and remote methods do. The context is declared here only: the
// script runtime hands calls to a LuaModuleCall that the player provides,
// which builds the context, so engine_script does not depend on engine_game.

#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"

namespace engine::scene {
class Scene;
}
namespace engine::game {
class SystemContext;
}

namespace engine::script {

using LuaFunction = std::function<std::expected<nlohmann::json, core::Error>(
    game::SystemContext& context, const nlohmann::json& args)>;

// Calls `fn` with a SystemContext for `scene` at simulation frame `frame`
// (ScriptRuntime::Options::module_call; the player's runtime provides it).
using LuaModuleCall = std::function<std::expected<nlohmann::json, core::Error>(
    scene::Scene& scene, std::uint64_t frame, const LuaFunction& fn, const nlohmann::json& args)>;

struct LuaFunctionDesc {
    std::string name{}; // a Lua identifier
    LuaFunction fn{};
};

struct LuaModuleDesc {
    std::string                  name{}; // require("<name>"): lowercase letters, digits, '_'
    std::vector<LuaFunctionDesc> functions{};
};

} // namespace engine::script
