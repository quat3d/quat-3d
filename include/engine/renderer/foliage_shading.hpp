#pragma once

// Thick-canopy transmission (ROADMAP R14.2): the CPU reference of
// csm_transmittance (assets/shaders/lib/csm.slang) and of the GBuffer's
// canopy-extinction encoding (lib/shading_model.slang).
//
// Low-poly trees model a crown as closed shells standing for a volume of
// leaves. Lit from behind, a camera-side face of such a shell is in the
// shadow of the shell's sun side, so thin-leaf transmission alone leaves the
// crown dark but for its silhouette. A real crown is a scattering medium: the
// sun reaches a leaf inside it through the leaves in between. A foliage
// material with a canopy extinction sigma > 0 (material_foliage.hpp) is lit
// from behind through its crown: the lighting pass reads the crown's
// thickness toward the sun from the sun's shadow map (the point's light-space
// depth minus the first caster's) and attenuates the sun by Beer-Lambert,
//
//   T = exp(-sigma * thickness),
//
// after translucent shadow maps (Dachsbacher & Stamminger, "Translucent
// Shadow Maps", EGSR 2003) and the shadow-map transmittance of Jimenez et al.
// ("Real-Time Realistic Skin Translucency", IEEE CG&A 2010). For leaves of
// random orientation (Ross's G = 0.5) sigma is half the leaf area density:
// 0.25-1 /m for broadleaf crowns (LAD 0.5-2 m^2/m^3), more for conifers.
//
// Every caster between the point and the sun counts as crown: the gap to a
// caster farther away counts too, so a distant caster still shadows (its
// thickness is large), but a thin opaque caster just in front of a crown
// (a wall) lets some light through. Thin leaves (cards, grass blades) keep
// sigma = 0 and the ordinary shadow.

namespace engine::renderer {

// Largest canopy extinction (1/m) a material and the GBuffer hold; mirrors
// FOLIAGE_MAX_CANOPY_EXTINCTION in lib/shading_model.slang.
inline constexpr float k_max_canopy_extinction = 10.0F;

// The share of the sun that crosses `thickness_m` of crown of extinction
// `sigma` (1/m); negative or non-finite inputs read as 0.
[[nodiscard]] float foliage_canopy_transmittance(float thickness_m, float sigma);

// The canopy extinction's channel in the GBuffer shading-model target
// (lib/shading_model.slang shading_foliage / foliage_lobe_unpack): sqrt(sigma
// / k_max_canopy_extinction) as 8-bit UNORM, and back.
[[nodiscard]] float foliage_canopy_pack(float sigma);
[[nodiscard]] float foliage_canopy_unpack(float channel);

} // namespace engine::renderer
