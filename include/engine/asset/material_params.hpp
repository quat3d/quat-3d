#pragma once

// The scalar PBR material parameters (PbrMaterialParams) and the texture
// flag / slot enums shared by MaterialAsset, the material override component
// and the shaders. Graphics-API-free, so components.hpp (and the installed
// SDK headers, P8) can use them without the Vulkan headers; the GPU-owning
// MaterialAsset lives in material_asset.hpp.

#include <array>
#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

namespace engine::asset {

// Which optional textures a material binds. Mirrors the MATERIAL_HAS_* bits in
// material.slang — keep the two in sync.
enum MaterialTextureFlags : std::uint32_t {
    material_has_base_color         = 1u << 0,
    material_has_normal             = 1u << 1,
    material_has_metallic_roughness = 1u << 2,
    material_has_emissive           = 1u << 3,
    material_has_occlusion          = 1u << 4,
    material_blend                  = 1u << 5, // alpha-blended (glTF BLEND) -> forward pass
    material_transmission           = 1u << 6, // refractive glass (KHR_materials_transmission)
    material_double_sided           = 1u << 7, // glTF doubleSided -> disable back-face culling
    material_has_thickness          = 1u << 8, // KHR_materials_volume thicknessTexture (G channel)
    // glTF alphaMode MASK: base-colour alpha x factor is tested against
    // alpha_cutoff (discard below) in every pass that draws the surface.
    material_alpha_mask             = 1u << 9,
    // Seasonal foliage (ROADMAP R25.2): the season_ramp below tints the base
    // colour and thins the surface by the year phase (material_season.hpp).
    // Drawn with the alpha-tested pipelines, since leaves drop.
    material_seasonal               = 1u << 10,
    // Parallax occlusion mapping (ROADMAP R28, material_parallax.hpp): a
    // height map is bound (MaterialTextures::height). Relief is drawn while
    // `parallax.x` (the height scale) is also > 0.
    material_has_height             = 1u << 11,
    // Foliage (ROADMAP R14.2, material_foliage.hpp): the GBuffer's two-sided
    // foliage shading model (thin-translucency back lighting with the lobe
    // in `foliage`), and the wind bending of the model it is part of.
    material_foliage                = 1u << 12,
    // Decals (R24.3) do not paint surfaces with this material: characters,
    // foliage. The deferred GBuffer marks them in the albedo's alpha
    // (the no-decals bit of the shading-model byte), the forward passes test the flag.
    material_no_decals              = 1u << 13,
};

// Texture slot indices for the per-slot KHR_texture_transform arrays below.
// Order matches the MaterialTextures fields and the shader-side convention.
enum MaterialTextureSlot : std::size_t {
    material_slot_base_color = 0,
    material_slot_normal,
    material_slot_metallic_roughness,
    material_slot_emissive,
    material_slot_occlusion,
    material_slot_thickness,
    material_slot_count,
};

// GPU uniform-buffer layout, std140-compatible (416 bytes). Field order and
// padding mirror PbrMaterialParams in material.slang exactly.
struct PbrMaterialParams {
    glm::vec4     base_color_factor{1.0F, 1.0F, 1.0F, 1.0F};
    glm::vec4     emissive_factor{0.0F, 0.0F, 0.0F, 0.0F}; // xyz used; w is padding
    float         metallic_factor    = 1.0F;
    float         roughness_factor   = 1.0F;
    float         occlusion_strength = 1.0F;
    float         normal_scale       = 1.0F;
    float         alpha_cutoff       = 0.5F;
    std::uint32_t flags              = 0;
    float         transmission_factor = 0.0F; // KHR_materials_transmission
    float         ior                 = 1.5F; // KHR_materials_ior
    // KHR_materials_volume: rgb = attenuation colour, w = attenuation distance
    // (0 = no attenuation; the spec default of +inf is stored as 0).
    glm::vec4     attenuation{1.0F, 1.0F, 1.0F, 0.0F};
    float         thickness = 0.0F;           // KHR_materials_volume thicknessFactor
    // KHR_materials_clearcoat (factors only; coat textures are a later slice)
    // and KHR_materials_diffuse_transmission (the factor: the share of the
    // diffuse lobe that leaves through the back face; thin foliage). The three
    // fill bytes 84..96 as scalar floats — the shader must mirror them as
    // scalars (a slang float3 would be std140-aligned to offset 96 and shift
    // the arrays below).
    float         clearcoat_factor     = 0.0F;
    float         clearcoat_roughness  = 0.0F;
    float         diffuse_transmission = 0.0F;
    // KHR_texture_transform, one affine UV transform per texture slot (indexed
    // by MaterialTextureSlot): uv' = M * uv + offset. Each uv_mat entry packs
    // the 2x2 rotation*scale matrix rows as (m00, m01, m10, m11); offsets are
    // packed two per vec4 (slot 2k -> xy, slot 2k+1 -> zw). Identity default.
    std::array<glm::vec4, material_slot_count> uv_mat{
        glm::vec4{1.0F, 0.0F, 0.0F, 1.0F}, glm::vec4{1.0F, 0.0F, 0.0F, 1.0F},
        glm::vec4{1.0F, 0.0F, 0.0F, 1.0F}, glm::vec4{1.0F, 0.0F, 0.0F, 1.0F},
        glm::vec4{1.0F, 0.0F, 0.0F, 1.0F}, glm::vec4{1.0F, 0.0F, 0.0F, 1.0F}};
    std::array<glm::vec4, material_slot_count / 2> uv_offset{};
    // Free parameters for an authored material shader (ROADMAP A6,
    // MaterialInput::params.shader_params); the built-in material ignores them.
    std::array<glm::vec4, 2> shader_params{};
    // Seasonal foliage (material_seasonal; R25.2, material_season.hpp): one key
    // per season (spring, summer, autumn, winter, at the middle of each), rgb =
    // base-colour multiplier, a = foliage density (1 full, 0 bare), blended by
    // the year phase with the season weights.
    std::array<glm::vec4, 4> season_ramp{glm::vec4{1.0F}, glm::vec4{1.0F}, glm::vec4{1.0F},
                                         glm::vec4{1.0F}};
    // x = per-instance spread of the phase (years, full width): neighbouring
    // trees turn and drop days apart; yzw spare.
    glm::vec4 season{0.0F};
    // Parallax occlusion mapping (material_has_height; R28,
    // material_parallax.hpp): x = height scale, the relief's full depth in
    // TEXCOORD_0 units (0 = off); y = reference plane, the height-map value
    // that lies on the polygon (0 = the map's top, everything recessed;
    // 1 = its bottom); zw spare.
    glm::vec4 parallax{0.0F};
    // Foliage (material_foliage; R14.2, material_foliage.hpp): x = forward-
    // scatter anisotropy g, y = back-face wrap, z = leaf flutter amplitude
    // (object units at 10 m/s), w = detail wave rate (Hz).
    glm::vec4 foliage{0.0F, 0.0F, 0.0F, 1.5F};
    // The model's bending: x = tip bend (fraction of the height at 10 m/s),
    // y = branch amplitude (object units at 10 m/s), z = sway (fraction of
    // the bend), w = natural frequency (Hz). Read on the CPU only.
    glm::vec4 foliage_wind{0.0F, 0.0F, 0.0F, 0.4F};
    // x = canopy extinction (1/m): 0 for thin leaves (cards, blades), whose
    // sun from behind is shadowed like any surface's; > 0 for geometry that
    // stands for a volume of leaves (closed crown shells), lit from behind
    // through its own thickness (engine/renderer/foliage_shading.hpp); yzw
    // spare.
    glm::vec4 foliage_canopy{0.0F};
};
static_assert(sizeof(PbrMaterialParams) == 416,
              "PbrMaterialParams must stay 416 bytes and std140-compatible to "
              "match material.slang");

} // namespace engine::asset
