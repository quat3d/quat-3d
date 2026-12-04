// animation.params / animation.set_params — an animation state machine's
// parameters and state (ROADMAP A14.3, issue #336). Authoring the machine
// itself (states, transitions, parameter declarations) is the
// `anim_state_machine` component through scene.update; these are the
// gameplay-time reads and writes, as Lua's e:set_anim_param does them.

#include <cmath>
#include <string>

#include <nlohmann/json.hpp>

#include "engine/scene/anim_state_machine.hpp"
#include "engine/scene/components.hpp"
#include "engine/scene/scene.hpp"
#include "internal.hpp"

namespace engine::remote::world {

namespace {

[[nodiscard]] std::expected<scene::AnimStateMachineComponent*, RpcError>
machine_of(entt::registry& r, entt::entity e) {
    auto* sm = r.try_get<scene::AnimStateMachineComponent>(e);
    if (sm == nullptr) {
        return bad_params("entity: no anim_state_machine (add one to the model root with scene.update)");
    }
    return sm;
}

[[nodiscard]] Json report(const entt::registry& r, entt::entity e, const scene::AnimStateMachineComponent& sm) {
    Json parameters = Json::object();
    for (const scene::AnimSmParameter& p : sm.parameters) parameters[p.name] = p.value;
    Json states = Json::array();
    for (const scene::AnimSmState& s : sm.states) states.push_back(s.name);
    Json out{{"entity", entity_json(e)},
             {"current", sm.current.empty() ? Json(nullptr) : Json(sm.current)},
             {"state_time", sm.state_time},
             {"parameters", std::move(parameters)},
             {"states", std::move(states)}};
    if (const auto* a = r.try_get<scene::Animator>(e)) {
        for (std::size_t i = 0; i < a->clips.size(); ++i) {
            if (a->clips[i].id() == a->clip.id()) out["clip"] = scene::animator_clip_name(*a, i);
        }
    }
    return out;
}

RpcResult animation_params(Context& ctx, const Json& params) {
    entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    auto sm = machine_of(r, *e);
    if (!sm) return std::unexpected(sm.error());
    return report(r, *e, **sm);
}

RpcResult animation_set_params(Context& ctx, const Json& params) {
    entt::registry& r = ctx.scene->registry();
    core::JsonFields f(params, "");
    auto e = required_entity(f, r, "entity");
    const Json* values = f.raw("parameters");
    std::string state;
    f.string("state", state, scene::k_anim_sm_max_name);
    if (auto ok = finish(f); !ok) return std::unexpected(ok.error());
    if (!e) return std::unexpected(e.error());
    auto sm = machine_of(r, *e);
    if (!sm) return std::unexpected(sm.error());
    if ((values == nullptr || values->is_null()) && state.empty()) {
        return bad_params("give parameters ({name: number|boolean}) and/or state (a state to jump to)");
    }
    // Validate everything before changing anything.
    scene::AnimStateMachineComponent next = **sm;
    if (values != nullptr && !values->is_null()) {
        if (!values->is_object()) return bad_params("parameters: expected {name: number|boolean}");
        for (const auto& [name, value] : values->items()) {
            float v = 0.0F;
            if (value.is_boolean()) {
                v = value == Json(true) ? 1.0F : 0.0F; // compared, not read: no get<> on request JSON
            } else if (!core::JsonFields::read_float(value, v)) {
                return bad_params("parameters." + name + ": expected a finite number or a boolean");
            }
            if (!scene::set_parameter(next, name, v)) {
                std::string declared;
                for (const auto& p : next.parameters) declared += (declared.empty() ? "" : ", ") + p.name;
                return bad_params("parameters." + name + ": not declared (declared: " +
                                  (declared.empty() ? "none" : declared) + ")");
            }
        }
    }
    if (!state.empty()) {
        if (scene::find_state(next, state) == nullptr) {
            std::string states;
            for (const auto& s : next.states) states += (states.empty() ? "" : ", ") + s.name;
            return bad_params("state: no state '" + state + "' (states: " + states + ")");
        }
        scene::jump_to_state(next, state); // entered on the next update (play mode); re-entering the current state restarts it
    }
    **sm = std::move(next);
    return report(r, *e, **sm);
}

} // namespace

void register_anim_state_commands(RpcServer& server, const ContextPtr& ctx) {
    server.add_method("animation.params",
                      "An animation state machine's parameters and state: {entity} -> {entity, "
                      "current, state_time, parameters: {name: value}, states, clip?}.",
                      [ctx](const Json& p) { return animation_params(*ctx, p); });
    server.add_method("animation.set_params",
                      "Set an animation state machine's parameters and/or jump to a state: {entity, "
                      "parameters?: {name: number|boolean}, state?} -> as animation.params.",
                      [ctx](const Json& p) { return animation_set_params(*ctx, p); });
}

} // namespace engine::remote::world
