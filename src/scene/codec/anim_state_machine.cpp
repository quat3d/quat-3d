// Codec component `anim_state_machine`: animation states over the Animator's
// clips, with transitions on named parameters (ROADMAP A14.3, #336; see
// include/engine/scene/anim_state_machine.hpp).
// Registered by the generated engine_components.cpp (ROADMAP S9); see
// include/engine/scene/component_registry.hpp and src/scene/codec/README.md.

#include <algorithm>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "engine/core/json_fields.hpp"
#include "engine/scene/anim_state_machine.hpp"
#include "engine/scene/component_registry.hpp"
#include "engine/scene/components.hpp"
#include "scene/component_json_internal.hpp"

namespace engine::scene::codec {

namespace {

using namespace detail;
using core::JsonFields;

constexpr core::EnumName<animation::BlendMode> k_blend_modes[] = {
    {"inertialize", animation::BlendMode::inertialize},
    {"crossfade", animation::BlendMode::crossfade}};

[[nodiscard]] json encode(const AnimStateMachineComponent& sm) {
    json states = json::array();
    for (const AnimSmState& s : sm.states) {
        states.push_back({{"name", s.name}, {"clip", s.clip}, {"speed", s.speed}, {"looping", s.looping}});
    }
    json transitions = json::array();
    for (const AnimSmTransition& t : sm.transitions) {
        json when = json::array();
        for (const AnimSmCondition& c : t.conditions) {
            when.push_back({{"parameter", c.parameter},
                            {"op", std::string(anim_compare_symbol(c.op))},
                            {"value", c.value}});
        }
        json out{{"from", t.from.empty() ? json("*") : json(t.from)},
                 {"to", t.to},
                 {"when", std::move(when)},
                 {"duration", t.duration},
                 {"blend", enum_name(k_blend_modes, t.blend)}};
        if (t.exit_time) out["exit_time"] = *t.exit_time;
        transitions.push_back(std::move(out));
    }
    json parameters = json::object();
    for (const AnimSmParameter& p : sm.parameters) parameters[p.name] = p.value;
    return {{"states", std::move(states)},
            {"transitions", std::move(transitions)},
            {"parameters", std::move(parameters)},
            {"initial", sm.initial},
            {"current", sm.current},
            {"state_time", sm.state_time}};
}

// A name field: 1..k_anim_sm_max_name characters.
void read_name(JsonFields& f, std::string_view key, std::string& out, bool required) {
    if (required && !f.has(key)) {
        f.fail(key, "required");
        return;
    }
    f.string(key, out, k_anim_sm_max_name);
    if (f.has(key) && out.empty()) f.fail(key, "expected a non-empty name");
}

// Decodes array `key` element by element with `decode(JsonFields&, T&)`;
// replaces `out` only when every element was valid.
template <typename T, typename Decode>
void read_array(JsonFields& f, std::string_view key, std::vector<T>& out, std::size_t max_count,
                Decode&& decode) {
    const json* v = f.raw(key);
    if (v == nullptr || v->is_null()) return;
    if (!v->is_array() || v->size() > max_count) {
        f.fail(key, "expected an array of at most " + std::to_string(max_count) + " entries");
        return;
    }
    std::vector<T> items;
    items.reserve(v->size());
    for (std::size_t i = 0; i < v->size(); ++i) {
        JsonFields item((*v)[i], "", f.strict());
        T value{};
        decode(item, value);
        if (auto ok = item.finish(); !ok) {
            f.fail(std::string(key) + "[" + std::to_string(i) + "]", ok.error().message);
            return;
        }
        items.push_back(std::move(value));
    }
    out = std::move(items);
}

void decode_state(JsonFields& f, AnimSmState& s) {
    read_name(f, "name", s.name, true);
    if (s.name == "*") f.fail("name", "'*' means any state in transitions; pick another name");
    if (!f.has("clip")) f.fail("clip", "required (one of the animator's clips)");
    f.string("clip", s.clip, k_max_asset_path);
    f.number("speed", s.speed, -100.0F, 100.0F).boolean("looping", s.looping);
}

void decode_condition(JsonFields& f, AnimSmCondition& c) {
    read_name(f, "parameter", c.parameter, true);
    std::string op = ">";
    f.string("op", op, 2);
    if (auto parsed = anim_compare_from_symbol(op)) {
        c.op = *parsed;
    } else {
        f.fail("op", "expected one of >, <, >=, <=, ==, !=");
    }
    f.number("value", c.value);
}

void decode_transition(JsonFields& f, AnimSmTransition& t) {
    std::string from = "*";
    f.string("from", from, k_anim_sm_max_name);
    t.from = from == "*" ? std::string() : from;
    read_name(f, "to", t.to, true);
    read_array(f, "when", t.conditions, k_anim_sm_max_conditions, decode_condition);
    if (const json* e = f.raw("exit_time"); e != nullptr && !e->is_null()) {
        float exit = 0.0F;
        if (!JsonFields::read_float(*e, exit) || exit < 0.0F || exit > 1000.0F) {
            f.fail("exit_time", "expected a number in [0, 1000] (fraction of the clip played)");
        } else {
            t.exit_time = exit;
        }
    }
    f.number("duration", t.duration, 0.0F, 10.0F);
    f.enumeration("blend", t.blend, k_blend_modes);
}

void decode_parameters(JsonFields& f, std::vector<AnimSmParameter>& out) {
    const json* v = f.raw("parameters");
    if (v == nullptr || v->is_null()) return;
    if (!v->is_object() || v->size() > k_anim_sm_max_parameters) {
        f.fail("parameters", "expected an object of at most " + std::to_string(k_anim_sm_max_parameters) +
                                 " {name: number} entries");
        return;
    }
    std::vector<AnimSmParameter> params;
    for (const auto& [name, value] : v->items()) {
        float x = 0.0F;
        if (name.empty() || name.size() > k_anim_sm_max_name) {
            f.fail("parameters", "names are 1.." + std::to_string(k_anim_sm_max_name) + " characters");
            return;
        }
        if (!JsonFields::read_float(value, x)) {
            f.fail("parameters." + name, "expected a number (booleans are 0 / 1)");
            return;
        }
        params.push_back({name, x});
    }
    std::ranges::sort(params, {}, &AnimSmParameter::name); // json objects are sorted already
    out = std::move(params);
}

// `animator` (when given) must have every state's clip: remote edits name
// clips the animator has; files load leniently (clips may still be loading).
void decode(JsonFields& f, AnimStateMachineComponent& sm, const Animator* animator) {
    read_array(f, "states", sm.states, k_anim_sm_max_states, decode_state);
    read_array(f, "transitions", sm.transitions, k_anim_sm_max_transitions, decode_transition);
    decode_parameters(f, sm.parameters);
    f.string("initial", sm.initial, k_anim_sm_max_name);
    f.string("current", sm.current, k_anim_sm_max_name);
    f.number("state_time", sm.state_time, 0.0F);
    if (!f.ok()) return;
    if (std::string problem = validate_state_machine(sm); !problem.empty()) {
        const std::size_t colon = problem.find(": ");
        f.fail(problem.substr(0, colon), colon == std::string::npos ? "invalid" : problem.substr(colon + 2));
        return;
    }
    if (animator == nullptr) return;
    for (std::size_t i = 0; i < sm.states.size(); ++i) {
        if (find_animator_clip(*animator, sm.states[i].clip)) continue;
        std::string available;
        for (std::size_t c = 0; c < animator->clips.size(); ++c) {
            available += (available.empty() ? "" : ", ") + animator_clip_name(*animator, c);
        }
        f.fail("states[" + std::to_string(i) + "].clip",
               "the animator has no clip '" + sm.states[i].clip + "' (available: " +
                   (available.empty() ? "none" : available) + ")");
        return;
    }
}

} // namespace

std::expected<void, core::Error> register_anim_state_machine(ComponentRegistry& registry) {
    ComponentCodec codec{.name = "anim_state_machine",
                         .summary = "Animation states over the animator's clips, with transitions on "
                                    "named parameters (play mode)",
                         .addable = true,
                         .writable = true,
                         .order = 2510};
    codec.encode = [](const entt::registry& r, entt::entity e, const EncodeOptions& /*options*/) {
        return encode(r.get<AnimStateMachineComponent>(e));
    };
    codec.apply = [](entt::registry& r, entt::entity e, const json& v, bool strict)
        -> std::expected<void, core::Error> {
        const Animator* animator = r.try_get<Animator>(e);
        if (strict && animator == nullptr) {
            return std::unexpected(core::Error{
                "anim_state_machine: the entity has no animator (a state machine drives a glTF "
                "model's animator: put it on the model's root)"});
        }
        const Animator* check = strict ? animator : nullptr;
        return merge<AnimStateMachineComponent>(
            r, e, v, "anim_state_machine", strict,
            [check](JsonFields& f, AnimStateMachineComponent& sm) { decode(f, sm, check); });
    };
    return registry.add(typed_codec<AnimStateMachineComponent>(std::move(codec)));
}

} // namespace engine::scene::codec
