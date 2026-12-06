#pragma once

// Decal — a deferred box-projected decal (ROADMAP R24.1). The entity's
// Transform places the unit box [-0.5, 0.5]³, so its scale is the decal's
// size in metres: x is the texture's width, z its height and y the depth the
// projection reaches. The decal projects along the box's local -Y axis onto
// whatever opaque surface lies inside the box, and writes the GBuffer's
// albedo, normal, roughness and metallic there (DecalPass, decal_apply.slang)
// before the lighting reads it. The texture's u runs along +X and v along +Z
// (the image's top edge at -Z), so a decal lying on the ground with an
// identity rotation reads upright to a camera looking along -Z.
//
// POD apart from the texture paths; the codec, the editor and the remote /
// Lua decal API read its fields, and the frame gathers it
// (src/app/decals_runtime.cpp).

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

namespace engine::scene {

// The GBuffer channels a decal writes (DecalChannel bits).
enum DecalChannel : std::uint32_t {
    decal_albedo = 1U << 0U,
    decal_normal = 1U << 1U,
    decal_roughness = 1U << 2U,
    decal_metallic = 1U << 3U,
    decal_emissive = 1U << 4U, // R24.3: the decal glows (`emissive_nits`)
};
inline constexpr std::uint32_t decal_all_channels =
    decal_albedo | decal_normal | decal_roughness | decal_metallic | decal_emissive;
// The default writes everything but metallic (paint, dirt, cracks and
// stains on dielectric surfaces leave the metalness alone).
inline constexpr std::uint32_t decal_default_channels = decal_albedo | decal_normal | decal_roughness;

struct Decal {
    // Textures (project-relative PNG / JPEG / KTX2 paths; empty = none).
    // The albedo's alpha shapes the decal's opacity even when the albedo
    // channel is masked off (a normal-only decal keeps its outline). The
    // normal map is tangent space (glTF convention: +X right, +Y up); `orm`
    // is glTF-packed: G roughness, B metallic (R occlusion is not used).
    std::string albedo;
    std::string normal_map;
    std::string orm;
    glm::vec4   color{1.0F};         // linear tint on the albedo; a = opacity
    float       roughness = 1.0F;    // factor on orm.g (the value without a texture)
    float       metallic = 0.0F;     // factor on orm.b (the value without a texture)
    float       normal_strength = 1.0F; // scales the normal map's tilt, 0..4
    // Emitted luminance (cd/m², linear rgb) of the decal_emissive channel,
    // shaped by the albedo texture's colour and the decal's opacity; it adds
    // to the surface's own emission (lit surfaces stay lit). Zero draws nothing.
    glm::vec3   emissive_nits{0.0F};
    std::uint32_t channels = decal_default_channels;
    // Angle fade (Kim 2012): full opacity while the surface faces the
    // projector within `angle_fade_start` degrees, none past
    // `angle_fade_end` (both 0..90, end >= start), so a decal does not smear
    // down the sides of whatever it lands on.
    float angle_fade_start = 60.0F;
    float angle_fade_end = 80.0F;
    // Fraction of the box's depth (0..1) over which the decal fades toward
    // its top and bottom faces, hiding where the box cuts through geometry.
    float edge_fade = 0.1F;
    // Later in the order draws on top; equal orders draw in entity order.
    std::int32_t sort_order = 0;
    // Distance from the camera (m) beyond which the decal is not drawn; it
    // fades out over the last `fade_length` m. 0 = always drawn.
    float fade_distance = 0.0F;
    float fade_length = 5.0F;
};

} // namespace engine::scene
