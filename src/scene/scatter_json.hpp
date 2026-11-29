#pragma once

// JSON forms of the R9.5 scatter data (private to the codec): the `curve` and
// `surface` objects of `scatter`, the `scatter_masks` list and the
// `scatter_brush` strokes. Decoders validate every field against the limits
// in scatter_domains.hpp and report errors as paths
// (scatter.curve.bands[1].across: ...). See docs/scatter.md for the format.

#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/json_fields.hpp"
#include "engine/scene/scatter_domains.hpp"

namespace engine::scene::detail {

[[nodiscard]] nlohmann::json encode_scatter_curve(const ScatterCurve& c);
[[nodiscard]] nlohmann::json encode_scatter_surface(const ScatterSurface& s);
[[nodiscard]] nlohmann::json encode_scatter_mask(const ScatterMask& m);
[[nodiscard]] nlohmann::json encode_scatter_stroke(const ScatterStroke& s);

// Merge `parent[key]` (an object) into `out`; absent or null leaves it.
void decode_scatter_curve(core::JsonFields& parent, std::string_view key, ScatterCurve& out);
void decode_scatter_surface(core::JsonFields& parent, std::string_view key, ScatterSurface& out);
// Replace `out` with the list `parent[key]`; absent leaves it.
void decode_scatter_masks(core::JsonFields& parent, std::string_view key, std::vector<ScatterMask>& out);
void decode_scatter_strokes(core::JsonFields& parent, std::string_view key, std::vector<ScatterStroke>& out);

// One element, for APIs that take a single mask or stroke (remote, Lua).
// Errors are recorded on `f`.
void decode_scatter_mask_fields(core::JsonFields& f, ScatterMask& m);
void decode_scatter_stroke_fields(core::JsonFields& f, ScatterStroke& s);

} // namespace engine::scene::detail
