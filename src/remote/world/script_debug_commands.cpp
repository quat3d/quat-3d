// script.inspect / script.call / script.eval — debugging running gameplay
// scripts (ROADMAP A10.3 / A14.2, issue #327). The work is ScriptRuntime's
// (engine/script/script_runtime.hpp, src/script/script_debug.cpp): it acts
// on the play session's own Lua state through the scripts' sandbox, under
// the callback limits. The threat model is in docs/scripting.md
// ("Debugging scripts"): this endpoint is loopback-only, token-gated and
// compiled out of shipping players.

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/scene/scene.hpp"
#include "engine/script/script_runtime.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

constexpr std::size_t   k_max_code = 16U << 10;
constexpr std::uint64_t k_default_eval_instructions = 1'000'000;
constexpr std::size_t   k_max_args = 16; // ScriptRuntime::call's limit

[[nodiscard]] std::expected<script::ScriptRuntime*, RpcError> running_scripts(const Context& ctx) {
    script::ScriptRuntime* rt = ctx.services.scripts ? ctx.services.scripts() : nullptr;
    if (rt == nullptr) return std::unexpected(unavailable("gameplay scripts").error());
    if (!rt->running()) {
        return rpc_fail(rpc_code::failed,
                        "no script session is running: scripts run in play mode (sim.play)");
    }
    return rt;
}

// `path`: an array of keys, or a dotted string ("inventory.slots").
[[nodiscard]] std::expected<std::vector<std::string>, RpcError> read_path(const Json* p) {
    std::vector<std::string> out;
    if (p == nullptr || p->is_null()) return out;
    if (p->is_string()) {
        const std::string& s = p->get_ref<const std::string&>();
        std::size_t start = 0;
        while (start <= s.size() && !s.empty()) {
            const std::size_t dot = std::min(s.find('.', start), s.size());
            if (dot == start) return bad_params("path: empty key in '" + s + "'");
            out.push_back(s.substr(start, dot - start));
            start = dot + 1;
        }
    } else if (p->is_array()) {
        for (const Json& k : *p) {
            if (!k.is_string() || k.get_ref<const std::string&>().empty()) {
                return bad_params("path: expected keys (strings)");
            }
            out.push_back(k.get<std::string>());
        }
    } else {
        return bad_params("path: expected a dotted string or an array of keys");
    }
    if (out.size() > 16) return bad_params("path: at most 16 keys");
    return out;
}

RpcResult script_inspect(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    const Json* path = f.raw("path");
    script::ScriptRuntime::InspectOptions options;
    f.integer("depth", options.depth, 1, 8).integer("max_entries", options.max_entries, 1, 2000);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    auto keys = read_path(path);
    if (!keys) return std::unexpected(keys.error());
    options.path = std::move(*keys);
    auto rt = running_scripts(ctx);
    if (!rt) return std::unexpected(rt.error());
    auto out = (*rt)->inspect(*e, options);
    if (!out) return bad_params(out.error().message);
    return *out;
}

[[nodiscard]] bool is_identifier(std::string_view s) {
    const auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (s.empty() || !alpha(s[0])) return false;
    return std::ranges::all_of(s, [&](char c) { return alpha(c) || (c >= '0' && c <= '9'); });
}

RpcResult script_call(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    std::string fn;
    if (!f.has("fn")) f.fail("fn", "required (a function the script defines on self or its module)");
    f.string("fn", fn, 64);
    if (!fn.empty() && !is_identifier(fn)) {
        f.fail("fn", "expected the name of a function the script defines (an identifier, e.g. "
                     "take_damage)");
    }
    const Json* args = f.raw("args");
    if (args != nullptr && !args->is_null() && (!args->is_array() || args->size() > k_max_args)) {
        f.fail("args", "expected an array of at most " + std::to_string(k_max_args) + " values");
    }
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    auto rt = running_scripts(ctx);
    if (!rt) return std::unexpected(rt.error());
    auto out = (*rt)->call(*e, fn, args != nullptr && !args->is_null() ? *args : Json::array());
    if (!out) return rpc_fail(rpc_code::failed, out.error().message);
    return *out;
}

RpcResult script_eval(Context& ctx, const Json& params) {
    const entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    std::string code;
    if (!f.has("code")) f.fail("code", "required (Lua source)");
    f.string("code", code, k_max_code);
    std::optional<entt::entity> entity;
    if (const Json* ref = f.raw("entity"); ref != nullptr && !ref->is_null()) {
        auto e = resolve_entity(r, *ref, "entity");
        if (!e) return std::unexpected(e.error());
        entity = *e;
    }
    std::uint64_t instructions = k_default_eval_instructions;
    f.integer("instructions", instructions, 1, 100'000'000);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    auto rt = running_scripts(ctx);
    if (!rt) return std::unexpected(rt.error());
    auto out = (*rt)->eval(code, entity, instructions);
    if (!out) return rpc_fail(rpc_code::failed, out.error().message);
    return Json{{"values", std::move(out->values)},
                {"output", out->output},
                {"truncated", out->output_truncated}};
}

} // namespace

void register_script_debug_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("script.inspect",
                      "A running script's self as JSON (raw, bounded): {entity, path?, depth?=3, "
                      "max_entries?=200} -> {entity, script, failed, value, truncated}.",
                      [ctx](const Json& p) { return script_inspect(*ctx, p); });
    server.add_method("script.call",
                      "Call a function a running script defines: {entity, fn, args?: []} -> "
                      "{results, truncated}. Errors disable the instance, as in a callback.",
                      [ctx](const Json& p) { return script_call(*ctx, p); });
    server.add_method("script.eval",
                      "Run Lua in the play session's sandbox: {code, entity? (binds self), "
                      "instructions?=1000000} -> {values, output, truncated}.",
                      [ctx](const Json& p) { return script_eval(*ctx, p); });
}

} // namespace engine::remote::world
