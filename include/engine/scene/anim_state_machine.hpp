#pragma once

// AnimStateMachineComponent — an animation state machine authored as scene
// data (ROADMAP A14.3, issue #336). Each state names one of the entity's
// Animator clips (with speed and looping); transitions move between states
// when every condition over the machine's named float parameters holds (and,
// optionally, once the state's clip has played `exit_time` of its length).
// A transition switches the Animator's clip; the Animator's own clip switch
// blends it (inertialized or crossfaded over the transition's `duration`,
// animation_system.hpp), so the machine only decides *which* clip plays.
//
// Parameters are set by gameplay (Lua `e:set_anim_param`, remote
// `animation.params`) and read by the conditions. The machine runs in play
// mode only (anim_state_machine_system), after scripts and before the scene
// tick samples the Animator, so a parameter set this frame takes effect this
// frame. `current` and `state_time` are scene data too: saving or
// snapshotting a playing scene keeps where the machine is.
//
// engine::animation::AnimStateMachine is the skeleton-level runtime this
// mirrors for code that samples clips itself; scenes use this component.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <entt/entity/fwd.hpp>

#include "engine/animation/inertialization.hpp"

namespace engine::scene {

struct Animator;

enum class AnimCompare : std::uint8_t { greater, less, greater_equal, less_equal, equal, not_equal };

struct AnimSmCondition {
    std::string parameter;
    AnimCompare op = AnimCompare::greater;
    float       value = 0.5F;
};

struct AnimSmState {
    std::string name;
    std::string clip; // an Animator clip, as the animator codec names it
    float       speed = 1.0F;
    bool        looping = true;
};

struct AnimSmTransition {
    std::string                  from; // a state name; empty = any state (never to itself)
    std::string                  to;
    std::vector<AnimSmCondition> conditions; // all must hold; none = always
    // Fire only once the state has played this fraction of its clip
    // (1 = one full play; above 1 counts loops). Absent: any time.
    std::optional<float>         exit_time;
    float                        duration = 0.25F; // blend seconds
    animation::BlendMode         blend = animation::BlendMode::inertialize;
};

struct AnimSmParameter {
    std::string name;
    float       value = 0.0F;
};

struct AnimStateMachineComponent {
    std::vector<AnimSmState>      states;
    std::vector<AnimSmTransition> transitions; // checked in order; the first that holds fires
    std::vector<AnimSmParameter>  parameters;  // sorted by name
    std::string                   initial;     // empty = the first state
    // Where the machine is (play mode). Empty until it starts; setting it
    // jumps there on the next update.
    std::string current;
    float       state_time = 0.0F; // seconds in `current`
    // Runtime: the state whose clip was last applied to the Animator (not
    // serialized). A `current` that differs from a non-empty `applied` means
    // "enter it" (a jump: state_time restarts); with `applied` empty — a
    // scene just loaded or restored — the machine resumes `current` where
    // state_time says it was.
    std::string applied;
    // Runtime (not serialized): enter `current` on the next update even when
    // it is the state already playing, so a jump to the current state, or a
    // self-transition, starts its clip over. Set by jump_to_state.
    bool reenter = false;
};

// Authoring limits (codec and remote).
inline constexpr std::size_t k_anim_sm_max_states = 64;
inline constexpr std::size_t k_anim_sm_max_transitions = 256;
inline constexpr std::size_t k_anim_sm_max_conditions = 8;
inline constexpr std::size_t k_anim_sm_max_parameters = 64;
inline constexpr std::size_t k_anim_sm_max_name = 64;

[[nodiscard]] std::string_view anim_compare_symbol(AnimCompare op);
[[nodiscard]] std::optional<AnimCompare> anim_compare_from_symbol(std::string_view symbol);

[[nodiscard]] const AnimSmState* find_state(const AnimStateMachineComponent& sm, std::string_view name);
[[nodiscard]] const AnimSmParameter* find_parameter(const AnimStateMachineComponent& sm,
                                                    std::string_view name);
// Sets an existing parameter; false when the machine declares none by that name.
bool set_parameter(AnimStateMachineComponent& sm, std::string_view name, float value);

// Jumps the machine to `state` on its next update, as the remote API and Lua
// do: a state other than the current one is entered as usual, and the
// current state is entered again, restarting its clip (a hard restart: the
// Animator's blend applies to a change of clip, so a clip re-entered while it
// plays is cut back to its start). The caller checks the state exists.
void jump_to_state(AnimStateMachineComponent& sm, std::string_view state);

// After an edit to state `edited` (clip, speed, looping): when it is the
// running state, its settings reach the Animator on the next update (the
// state keeps its time). Nothing for any other state.
void state_edited(AnimStateMachineComponent& sm, std::string_view edited);

// An Animator clip's name as the animator codec writes it: the glTF name, or
// "#<index>" when unnamed (or not loaded yet).
[[nodiscard]] std::string animator_clip_name(const Animator& animator, std::size_t index);
// The index in Animator::clips of the clip named `name`.
[[nodiscard]] std::optional<std::size_t> find_animator_clip(const Animator& animator,
                                                            std::string_view name);

// Problems that make the machine unusable (unknown state names in
// transitions or `initial`, conditions over undeclared parameters,
// duplicate names), in authoring order; empty when it is consistent.
[[nodiscard]] std::string validate_state_machine(const AnimStateMachineComponent& sm);

// Advances every machine on an entity with an Animator by `dt`: enters the
// initial (or a newly set `current`) state, then fires the first transition
// whose conditions hold, switching the Animator's clip, speed and looping
// with the transition's blend. Play mode only (see the header comment).
void anim_state_machine_system(entt::registry& registry, float dt);

} // namespace engine::scene
