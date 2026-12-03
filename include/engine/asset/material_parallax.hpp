#pragma once

// Parallax occlusion mapping material data (ROADMAP R28).
//
// A material with a height map (MaterialTextures::height, material_has_height)
// and a height scale > 0 draws relief: the GBuffer and shadow passes march
// the height field per pixel (assets/shaders/lib/parallax.slang; CPU
// reference engine/renderer/parallax.hpp) and write the displaced depth.
//
// Units:
//   - height scale: the relief's full depth (height-map value 1 to 0) in
//     TEXCOORD_0 units, so the relief scales with the texture: a texture
//     repeating every T metres with scale s is s x T metres deep. Range
//     [0, k_max_height_scale]; 0 turns the relief off.
//   - reference plane: the height-map value lying on the polygon, [0, 1].
//     0 puts the map's top on the surface (everything recessed, the default);
//     0.5 its middle. Relief above the polygon is drawn but its depth is
//     clamped to the polygon's (conservative depth), see parallax.slang.
//   - the height map is linear, R channel, 1 = high; it is sampled with the
//     normal map's KHR_texture_transform.

#include <cstddef>
#include <expected>
#include <optional>
#include <string_view>

#include "engine/asset/material_params.hpp"
#include "engine/core/error.hpp"

namespace engine::asset {

inline constexpr float k_max_height_scale = 0.25F;

// The material's height scale and reference plane (PbrMaterialParams::parallax).
[[nodiscard]] inline float material_height_scale(const PbrMaterialParams& p) {
    return p.parallax.x;
}
[[nodiscard]] inline float material_height_reference(const PbrMaterialParams& p) {
    return p.parallax.y;
}

// Whether the parameters ask for relief: a height map bound and a scale > 0.
[[nodiscard]] inline bool material_has_relief(const PbrMaterialParams& p) {
    return (p.flags & material_has_height) != 0 && material_height_scale(p) > 0.0F;
}

struct MaterialAsset;

// Whether `material` asks for relief on the built-in program (authored
// programs draw flat), whether or not its height map has loaded yet. The
// passes build their relief pipelines on the first such material
// (MeshPass::prewarm_relief, ShadowPass::prewarm_relief): when it enters the
// scene, not frames later when its height map finishes streaming.
[[nodiscard]] bool material_asks_for_relief(const MaterialAsset& material);

// Whether `material` draws relief now: it asks for relief and its height map
// has loaded. Until the map arrives the
// pass would bind the 1x1 white fallback (H = 1 everywhere) and shift the
// material by the reference plane, so it draws flat instead (#459). The
// GBuffer (renderer::gbuffer_variant) and the shadow casters both decide by
// this, so a surface is relief in every pass or in none.
[[nodiscard]] bool material_draws_relief(const MaterialAsset& material);

// ---- Authoring: glTF material extras ------------------------------------------
//
//   "extras": {"quat_parallax": {
//       "height_texture": {"index": 3},   // a glTF texture (linear, R = height)
//       "scale": 0.01,                    // [0, 0.25] TEXCOORD_0 units
//       "reference": 0.0                  // optional, [0, 1], default 0
//   }}
//
// The engine's scene JSON overrides scale and reference per entity
// (material fields height_scale / height_reference, scene::material_fields).
inline constexpr std::string_view k_parallax_extras_key = "quat_parallax";

struct ParallaxExtras {
    std::size_t height_texture = 0; // index into the glTF's textures
    float       scale = 0.0F;
    float       reference = 0.0F;
};

// Reads `extras_json` (a material's extras object as JSON text, untrusted):
// the block when it holds a valid quat_parallax object, nullopt when it has
// none; an error naming the field when the text is not JSON or the block is
// malformed. `texture_count` bounds height_texture.index.
[[nodiscard]] std::expected<std::optional<ParallaxExtras>, core::Error>
read_parallax_extras(std::string_view extras_json, std::size_t texture_count);

// Applies `extras` to `params`: the scale and reference, and
// material_has_height when `has_texture` (the texture resolved to an image).
void apply_parallax(const ParallaxExtras& extras, bool has_texture, PbrMaterialParams& params);

} // namespace engine::asset
