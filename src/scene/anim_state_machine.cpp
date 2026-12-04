// Animation state machines as scene data — see
// include/engine/scene/anim_state_machine.hpp (ROADMAP A14.3, #336).

#include "engine/scene/anim_state_machine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

#include <entt/entity/registry.hpp>

#include "engine/scene/components.hpp"

namespace engine::scene {

namespace {

constexpr std::array<std::pair<AnimCompare, std::string_view>, 6> k_symbols{{
    {AnimCompare::greater, ">"},
    {AnimCompare::less, "<"},
    {AnimCompare::greater_equal, ">="},
    {AnimCompare::less_equal, "<="},
    {AnimCompare::equal, "=="},
    {AnimCompare::not_equal, "!="},
}};

[[nodiscard]] bool compare(float lhs, AnimCompare op, float rhs) {
    switch (op) {
    case AnimCompare::greater: return lhs > rhs;
    case AnimCompare::less: return lhs < rhs;
    case AnimCompare::greater_equal: return lhs >= rhs;
    case AnimCompare::less_equal: return lhs <= rhs;
    case AnimCompare::equal: return lhs == rhs; // parameters are set, not computed: exact
    case AnimCompare::not_equal: return lhs != rhs;
    }
    return false;
}

[[nodiscard]] bool conditions_hold(const AnimStateMachineComponent& sm, const AnimSmTransition& t) {
    return std::ranges::all_of(t.conditions, [&](const AnimSmCondition& c) {
        const AnimSmParameter* p = find_parameter(sm, c.parameter);
        return p != nullptr && compare(p->value, c.op, c.value);
    });
}

// The clip `state` plays on `animator`, if it has one by that name.
[[nodiscard]] const asset::AssetHandle<animation::AnimClipAsset>*
state_clip(const Animator& animator, const AnimSmState& state) {
    const auto index = find_animator_clip(animator, state.clip);
    return index ? &animator.clips[*index] : nullptr;
}

// How much of its clip the state has played (1 = once).
[[nodiscard]] float played_fraction(const AnimStateMachineComponent& sm, const Animator& animator,
                                    const AnimSmState& state) {
    const auto* clip = state_clip(animator, state);
    if (clip == nullptr || !clip->is_loaded() || (*clip)->duration <= 0.0F) return 0.0F;
    return sm.state_time * std::abs(state.speed) / (*clip)->duration;
}

// Switches the Animator to `state`; `blend` / `duration` come from the
// transition (an entry without one keeps the Animator's own).
void enter(AnimStateMachineComponent& sm, Animator& animator, const AnimSmState& state,
           const AnimSmTransition* via) {
    // Re-entering the state that is playing (a self-transition, a jump to the
    // current state) restarts its clip; a different state that shares the
    // clip carries on from where the clip is.
    const bool restart = sm.applied != state.name; // TEMP mutation: inverted
    sm.current = state.name;
    sm.applied = state.name;
    sm.state_time = 0.0F;
    sm.reenter = false;
    if (via != nullptr) {
        animator.blend_mode = via->blend;
        animator.blend_time = via->duration;
    }
    animator.speed = state.speed;
    animator.looping = state.looping;
    // A different clip starts from its beginning; the same clip does only
    // when the state itself is re-entered (a non-looping clip clamped at its
    // end plays again).
    if (const auto* clip = state_clip(animator, state); clip != nullptr) {
        const bool changed = clip->id() != animator.clip.id();
        animator.clip = *clip;
        if (changed || restart) animator.time = 0.0F;
    }
}

// A machine decoded with a `current` (a saved or snapshotted playing scene)
// carries on where it was: the Animator gets the state's clip, speed and
// looping, but state_time (and the clip's time, when it is already on it)
// is kept — unlike enter(), which starts the state anew.
void resume(AnimStateMachineComponent& sm, Animator& animator, const AnimSmState& state) {
    sm.applied = state.name;
    animator.speed = state.speed;
    animator.looping = state.looping;
    if (const auto* clip = state_clip(animator, state); clip != nullptr && clip->id() != animator.clip.id()) {
        animator.clip = *clip;
        animator.time = sm.state_time * std::abs(state.speed);
    }
}

} // namespace

std::string_view anim_compare_symbol(AnimCompare op) {
    for (const auto& [value, symbol] : k_symbols) {
        if (value == op) return symbol;
    }
    return "?";
}

std::optional<AnimCompare> anim_compare_from_symbol(std::string_view symbol) {
    for (const auto& [value, s] : k_symbols) {
        if (s == symbol) return value;
    }
    return std::nullopt;
}

const AnimSmState* find_state(const AnimStateMachineComponent& sm, std::string_view name) {
    const auto it = std::ranges::find(sm.states, name, &AnimSmState::name);
    return it != sm.states.end() ? &*it : nullptr;
}

const AnimSmParameter* find_parameter(const AnimStateMachineComponent& sm, std::string_view name) {
    const auto it = std::ranges::lower_bound(sm.parameters, name, {}, &AnimSmParameter::name);
    return it != sm.parameters.end() && it->name == name ? &*it : nullptr;
}

bool set_parameter(AnimStateMachineComponent& sm, std::string_view name, float value) {
    const auto it = std::ranges::lower_bound(sm.parameters, name, {}, &AnimSmParameter::name);
    if (it == sm.parameters.end() || it->name != name) return false;
    it->value = value;
    return true;
}

void jump_to_state(AnimStateMachineComponent& sm, std::string_view state) {
    sm.current = std::string(state);
    sm.reenter = true;
}

void state_edited(AnimStateMachineComponent& sm, std::string_view edited) {
    // An empty `applied` makes the next update re-apply `current` where
    // state_time says it is (the restore path), not restart it.
    if (!sm.current.empty() && sm.current == edited) sm.applied.clear();
}

std::string animator_clip_name(const Animator& animator, std::size_t index) {
    const auto& h = animator.clips[index];
    if (h.valid() && h.is_loaded() && !h->name.empty()) return h->name;
    return "#" + std::to_string(index);
}

std::optional<std::size_t> find_animator_clip(const Animator& animator, std::string_view name) {
    for (std::size_t i = 0; i < animator.clips.size(); ++i) {
        if (animator_clip_name(animator, i) == name) return i;
    }
    return std::nullopt;
}

std::string validate_state_machine(const AnimStateMachineComponent& sm) {
    for (std::size_t i = 0; i < sm.states.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            if (sm.states[j].name == sm.states[i].name) {
                return "states[" + std::to_string(i) + "]: duplicate state name '" + sm.states[i].name + "'";
            }
        }
    }
    for (std::size_t i = 1; i < sm.parameters.size(); ++i) {
        if (sm.parameters[i - 1].name == sm.parameters[i].name) {
            return "parameters: duplicate name '" + sm.parameters[i].name + "'";
        }
    }
    const auto state_list = [&] {
        std::string out;
        for (const AnimSmState& s : sm.states) out += (out.empty() ? "" : ", ") + s.name;
        return out.empty() ? std::string("none") : out;
    };
    if (!sm.initial.empty() && find_state(sm, sm.initial) == nullptr) {
        return "initial: no state '" + sm.initial + "' (states: " + state_list() + ")";
    }
    if (!sm.current.empty() && find_state(sm, sm.current) == nullptr) {
        return "current: no state '" + sm.current + "' (states: " + state_list() + ")";
    }
    for (std::size_t i = 0; i < sm.transitions.size(); ++i) {
        const AnimSmTransition& t = sm.transitions[i];
        const std::string where = "transitions[" + std::to_string(i) + "]";
        if (!t.from.empty() && find_state(sm, t.from) == nullptr) {
            return where + ".from: no state '" + t.from + "' (states: " + state_list() + ")";
        }
        if (find_state(sm, t.to) == nullptr) {
            return where + ".to: no state '" + t.to + "' (states: " + state_list() + ")";
        }
        for (std::size_t c = 0; c < t.conditions.size(); ++c) {
            if (find_parameter(sm, t.conditions[c].parameter) == nullptr) {
                return where + ".when[" + std::to_string(c) + "]: no parameter '" +
                       t.conditions[c].parameter + "' (declare it in parameters)";
            }
        }
    }
    return {};
}

void anim_state_machine_system(entt::registry& registry, float dt) {
    for (auto [entity, sm, animator] : registry.view<AnimStateMachineComponent, Animator>().each()) {
        (void)entity;
        if (sm.states.empty()) continue;
        // Restored mid-state (nothing applied yet in this run): carry on.
        if (sm.applied.empty() && !sm.current.empty()) {
            if (const AnimSmState* restored = find_state(sm, sm.current)) resume(sm, animator, *restored);
        }
        // Enter the initial state, or one `current` was set to.
        if (sm.current.empty() || sm.current != sm.applied || sm.reenter) {
            const AnimSmState* target = !sm.current.empty() ? find_state(sm, sm.current) : nullptr;
            if (target == nullptr && !sm.initial.empty()) target = find_state(sm, sm.initial);
            if (target == nullptr) target = &sm.states.front();
            enter(sm, animator, *target, nullptr);
            continue; // the new state's first frame; transitions from the next
        }
        sm.state_time += dt;
        const AnimSmState* current = find_state(sm, sm.current);
        if (current == nullptr) continue; // validated on write; a stale name waits for a fix
        for (const AnimSmTransition& t : sm.transitions) {
            if (!t.from.empty() ? t.from != sm.current : t.to == sm.current) continue;
            if (t.exit_time && played_fraction(sm, animator, *current) < *t.exit_time) continue;
            if (!conditions_hold(sm, t)) continue;
            if (const AnimSmState* to = find_state(sm, t.to); to != nullptr) {
                enter(sm, animator, *to, &t);
                break;
            }
        }
    }
}

} // namespace engine::scene
