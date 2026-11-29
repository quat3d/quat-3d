#pragma once

// Seasonal foliage (ROADMAP R25.2): how a material_seasonal surface looks at a
// year phase. This is the CPU reference of assets/shaders/lib/seasonal.slang
// (SeasonalFoliage); the GPU tests compare the two.
//
// A material carries a ramp of four keys, one per season at its middle
// (spring 0.125, summer 0.375, autumn 0.625, winter 0.875 of the year phase;
// engine/scene/season.hpp). Each key's rgb multiplies the base colour and its
// alpha is the foliage density. The keys blend with the season weights, Hann
// windows one season wide that sum to 1, so colour and density change
// smoothly through the year.
//
// Two hashes (pcg3d, engine/core/pcg.hpp) decorrelate the trees:
//   - spread: each instance's phase is offset by up to +-spread / 2, hashed
//     from its world origin, so neighbouring trees turn and drop days apart;
//   - leaf drop: the surface is divided into cells of k_leaf_cell_m in object
//     space; a cell is kept while its hash (salted with the instance) is below
//     the density. As density falls the canopy thins cell by cell and is bare
//     at 0, in the colour and shadow passes alike.

#include <array>
#include <expected>
#include <string_view>

#include <glm/glm.hpp>

#include "engine/asset/material_params.hpp"
#include "engine/core/error.hpp"

namespace engine::asset {

inline constexpr float k_leaf_cell_m = 0.15F; // leaf-cluster cell edge (object space)

// Hann-window weights of the four seasons at `phase` (any real; wrapped),
// the same windows as scene::season_weights.
[[nodiscard]] std::array<float, 4> material_season_weights(float phase);

// [0, 1): the instance's hash, from its world-space origin.
[[nodiscard]] float seasonal_instance_hash(glm::vec3 instance_origin);

// The instance's phase: `phase` offset by (hash - 0.5) x spread, wrapped.
[[nodiscard]] float seasonal_instance_phase(float phase, float spread_years, float instance_hash);

struct SeasonalLook {
    glm::vec3 tint{1.0F};  // base-colour multiplier
    float     density = 1.0F; // foliage kept (0 bare .. 1 full)
};

// The ramp at the instance's phase.
[[nodiscard]] SeasonalLook seasonal_look(const PbrMaterialParams& params, float instance_phase);

// [0, 1): the leaf cell's hash at `object_pos`, salted with the instance.
[[nodiscard]] float seasonal_leaf_hash(glm::vec3 object_pos, float instance_hash);

// Whether the surface at `object_pos` is still in leaf.
[[nodiscard]] bool seasonal_leaf_kept(float density, glm::vec3 object_pos, float instance_hash);

struct MaterialAsset;

// Whether `material` draws as seasonal foliage: material_seasonal set and the
// built-in program. The GBuffer (renderer::gbuffer_variant) and the shadow
// casters both decide by this, so a material is seasonal in every pass or in
// none. Authored material shaders (ROADMAP A6) do not take seasons yet
// (R25.2.2): they draw by their alpha mode, without leaf drop or ramp.
[[nodiscard]] bool material_is_seasonal(const MaterialAsset& material);

// ---- Authoring: glTF material extras ------------------------------------------
//
//   "extras": {"quat_seasonal": {
//       "ramp": [[r, g, b, density], x4],  // spring, summer, autumn, winter
//       "spread_years": 0.03                // optional, default 0
//   }}
//
// rgb in [0, 8] (base-colour multipliers: from a green base to an orange
// autumn takes ~5x red), density in [0, 1], spread in
// [0, 0.5]. Applying sets material_seasonal and the ramp.
inline constexpr std::string_view k_season_extras_key = "quat_seasonal";
inline constexpr float            k_max_season_tint = 8.0F;
inline constexpr float            k_max_season_spread = 0.5F;

// Reads `extras_json` (a material's extras object as JSON text, untrusted):
// true when it holds a valid quat_seasonal block (applied to `params`), false
// when it has none; an error, with `params` unchanged, when the text is not
// JSON or the block is malformed.
[[nodiscard]] std::expected<bool, core::Error> apply_season_extras(std::string_view extras_json,
                                                                   PbrMaterialParams& params);

} // namespace engine::asset
