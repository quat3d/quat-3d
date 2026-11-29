#pragma once

// Editing scatter brush layers from requests (ROADMAP R9.5): the parameter
// checks and the append rule the remote API (scatter.stroke) and Lua
// (scatter.stroke) share. Not part of the installed SDK: it reads JSON
// request parameters, which games do not need; they edit ScatterBrush
// directly or through the component codec.

#include <cstddef>
#include <cstdint>
#include <expected>

#include <entt/entity/fwd.hpp>
#include <glm/glm.hpp>

#include "engine/core/error.hpp"
#include "engine/core/json_fields.hpp"
#include "engine/scene/scatter_domains.hpp"

namespace engine::scene {

// Reads a stroke's `op` (add | erase), `radius`, `density`, `strength` and
// `seed` from request parameters (the centre is the caller's to read).
// `has_seed` tells whether a seed was given. Errors are recorded on `fields`.
void read_stroke_options(core::JsonFields& fields, ScatterStroke& stroke, bool& has_seed);

// Appends `stroke` to the ScatterBrush of `e` (adding one), its centre given
// in world XZ and stored relative to the entity, so the layer moves with it.
// Without `has_seed` the stroke gets next_stroke_seed(). Returns the seed.
// Errors: the brush is full (k_scatter_max_strokes). A stroke added is
// reported to the scene change log (mark_component_changed, "scatter_brush").
[[nodiscard]] std::expected<std::uint32_t, core::Error>
append_stroke(entt::registry& registry, entt::entity e, glm::vec2 centre_world, ScatterStroke stroke,
              bool has_seed);

// Removes the last `count` strokes of the ScatterBrush of `e` (undo_strokes)
// and returns how many were removed; removing any is reported to the scene
// change log. Errors: `e` has no ScatterBrush.
[[nodiscard]] std::expected<std::size_t, core::Error> undo_brush_strokes(entt::registry& registry, entt::entity e,
                                                                         std::size_t count);

} // namespace engine::scene
