#pragma once

// Foliage materials (ROADMAP R14.2): the GBuffer's two-sided foliage shading
// model and the wind bending of the models they are part of.
//
// A material with material_foliage set
//   * shades with the foliage model (assets/shaders/lib/shading_model.slang):
//     the standard front lobes, and thin-translucency back lighting with an
//     energy-conserving wrap and a Henyey–Greenstein forward-scatter lobe
//     (lib/diffuse_transmission.slang foliage_transmission), letting through
//     its diffuse_transmission share;
//   * makes the model bend in the wind (engine/renderer/foliage_wind.hpp):
//     an InstancedMesh model, or a MeshRenderer entity, with a foliage
//     material bends as a whole (bark included) with the first foliage
//     material's `wind` settings; that material's leaves (and every foliage
//     material's) flutter with their own.
//
// Authoring, glTF material extras (kept by quat-cook like quat_seasonal):
//
//   "extras": {"quat_foliage": {
//       "transmission": 0.4,   // optional: the diffuse transmission share [0, 1]
//                              //   (else KHR_materials_diffuse_transmission's)
//       "scatter": 0.5,        // forward-scatter anisotropy g [0, 0.95]
//       "wrap": 0.3,           // back-face wrap [0, 1]
//       "flutter": 0.03,       // leaf flutter amplitude, model units at 10 m/s [0, 1]
//       "flutter_hz": 1.5,     // detail wave rate [0, 10]
//       "canopy_extinction": 0.5, // 1/m [0, 10]: > 0 for closed crown shells,
//                              //   lit from behind through their thickness
//                              //   (engine/renderer/foliage_shading.hpp);
//                              //   0 (default) for thin leaves
//       "wind": {              // the model's bending (optional: no bend)
//           "bend": 0.04,      // tip deflection / height at 10 m/s [0, 1]
//           "branch": 0.08,    // branch amplitude, model units at 10 m/s [0, 2]
//           "sway": 0.35,      // sway around the mean bend [0, 1]
//           "frequency_hz": 0.4 // natural sway frequency [0.05, 5]
//       }
//   }}
//
// Every field is optional; the defaults are a plain thin leaf (scatter 0.5,
// wrap 0.3, no canopy extinction, no flutter, no bend). Scenes tune them per
// entity with the material override fields (material_override.hpp) and per
// InstancedMesh with `wind_scale`.

#include <expected>
#include <string_view>

#include "engine/asset/material_params.hpp"
#include "engine/core/error.hpp"
#include "engine/renderer/foliage_shading.hpp"
#include "engine/renderer/foliage_wind.hpp"

namespace engine::asset {

struct MaterialAsset;

inline constexpr std::string_view k_foliage_extras_key = "quat_foliage";
inline constexpr float            k_max_foliage_scatter = 0.95F;
inline constexpr float            k_default_foliage_scatter = 0.5F;
inline constexpr float            k_default_foliage_wrap = 0.3F;

// Whether `material` shades as foliage (material_foliage set).
[[nodiscard]] bool material_is_foliage(const MaterialAsset& material);
[[nodiscard]] bool material_is_foliage(const PbrMaterialParams& params);

// Marks `params` as foliage with the default lobe (what setting the override
// field `foliage` does; leaves the other fields as they are).
void make_foliage(PbrMaterialParams& params);

// The wind settings a foliage material carries (its `wind` block and leaf
// flutter); all zero for a material that is not foliage.
[[nodiscard]] renderer::FoliageWindSettings foliage_wind_settings(const PbrMaterialParams& params);

// Reads `extras_json` (a material's extras object as JSON text, untrusted):
// true when it holds a valid quat_foliage block (applied to `params`), false
// when it has none; an error, with `params` unchanged, when the text is not
// JSON or the block is malformed.
[[nodiscard]] std::expected<bool, core::Error> apply_foliage_extras(std::string_view extras_json,
                                                                    PbrMaterialParams& params);

} // namespace engine::asset
