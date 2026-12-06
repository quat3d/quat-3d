#pragma once

// Deferred decals (ROADMAP R24.1): the GPU record DecalPass uploads and the
// CPU reference of everything its shaders compute (lib/decal.slang,
// decal_cull.slang, decal_apply.slang), which the tests compare against.
//
// A decal is the unit box [-0.5, 0.5]³ placed by an affine world matrix. It
// projects along the box's local -Y axis (the surface it lands on faces +Y);
// its texture's u runs along +X and v along +Z. Screen-space deferred decals
// after Kim, "Screen Space Decals in Warhammer 40,000: Space Marine"
// (SIGGRAPH 2012 talk): a pixel's GBuffer position, rebuilt from depth, is
// moved into the box; inside it the decal's albedo / normal / roughness /
// metallic blend over the GBuffer, faded by the angle between the surface
// and the projector so the decal does not smear down vertical sides.
//
// Texture LOD: the box has no screen-space derivatives of its own (a
// neighbouring pixel may lie on another surface, the classic edge-mip
// artefact of deferred decals; Wronski, "Fixing screen-space deferred
// decals", 2015). The UV footprint is instead the ray differential of the
// pixel (Igehy, "Tracing Ray Differentials", SIGGRAPH 1999): the rays through
// the neighbouring pixel centres are intersected with the plane of the
// surface at the pixel (its geometric normal from the depth buffer), and
// the hit offsets are moved into the box (decal_uv_gradients).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>

namespace engine::renderer {

// At most this many decals are drawn per frame (the nearest, when a scene
// has more: select_decals). The apply pass keeps one bit per decal per tile
// in shared memory (decal_apply.slang DECAL_MAX_COUNT).
inline constexpr std::uint32_t decal_max_count = 1024;
// Distinct textures one frame's decals sample (decal_apply.slang
// DECAL_MAX_TEXTURES); decals past it lose the textures that do not fit.
inline constexpr std::uint32_t decal_max_textures = 64;
// A texture slot that samples nothing.
inline constexpr std::uint32_t decal_no_texture = 0xFFFFFFFFU;
// Screen tiles of the apply pass, pixels per side (its workgroup).
inline constexpr std::uint32_t decal_tile_size = 16;

// DecalChannel bits (engine/scene/decal.hpp) as the shader reads them, plus
// the mirrored-frame flag the CPU sets from the matrix.
inline constexpr std::uint32_t decal_channel_albedo = 1U << 0U;
inline constexpr std::uint32_t decal_channel_normal = 1U << 1U;
inline constexpr std::uint32_t decal_channel_roughness = 1U << 2U;
inline constexpr std::uint32_t decal_channel_metallic = 1U << 3U;
// R24.3: the decal adds light to the surface's emission (its `emissive` radiance
// times the albedo texture's colour, weighted by the decal's opacity).
inline constexpr std::uint32_t decal_channel_emissive = 1U << 4U;
inline constexpr std::uint32_t decal_channel_mask = 0x1FU;
inline constexpr std::uint32_t decal_flag_mirrored = 1U << 31U;

// std430 mirror of DecalGpu in lib/decal.slang (176 bytes).
struct DecalGpu {
    glm::vec4  box_to_world[3]{}; // rows of the 3x4 affine: world = row_i . (q, 1)
    glm::vec4  world_to_box[3]{}; // rows of its inverse: q = row_i . (p, 1)
    glm::vec4  color{1.0F};       // linear tint rgb, a opacity
    glm::vec4  surface{0.0F};     // x roughness, y metallic, z normal strength, w edge fade
    glm::vec4  fade{0.0F};        // x cos(angle start), y cos(angle end), z distance (0 none), w length
    glm::uvec4 textures{decal_no_texture, decal_no_texture, decal_no_texture, 0U};
    // textures: x albedo slot, y normal slot, z orm slot, w channels | decal_flag_mirrored
    glm::vec4  emissive{0.0F};    // rgb emitted radiance in HDR units (the GBuffer emissive target's), w unused
};
static_assert(sizeof(DecalGpu) == 176, "must match lib/decal.slang DecalGpu");

// std430 mirror of DecalBoundsGpu (decal_cull.slang's output, 32 bytes):
// the screen rectangle the box covers in pixels (empty when min > max: the
// decal is culled), its NDC depth range and its distance fade.
struct DecalBoundsGpu {
    glm::vec4 rect{1.0F, 1.0F, 0.0F, 0.0F}; // min x, min y, max x, max y (pixels, inclusive)
    glm::vec4 depth{0.0F};                  // x min NDC z, y max NDC z, z distance fade, w unused
};
static_assert(sizeof(DecalBoundsGpu) == 32, "must match decal_cull.slang DecalBoundsGpu");

// What a decal looks like (engine/scene/decal.hpp's fields without the
// texture paths; the slots come from the frame's DecalTextures).
struct DecalLook {
    glm::vec4     color{1.0F};
    float         roughness = 1.0F;
    float         metallic = 0.0F;
    float         normal_strength = 1.0F;
    glm::vec3     emissive{0.0F}; // radiance in HDR units (>= 0), used with decal_channel_emissive
    std::uint32_t channels = decal_channel_albedo | decal_channel_normal | decal_channel_roughness;
    float         angle_fade_start_deg = 60.0F;
    float         angle_fade_end_deg = 80.0F;
    float         edge_fade = 0.1F;
    float         fade_distance = 0.0F; // 0 = no distance fade
    float         fade_length = 5.0F;
    std::uint32_t albedo_slot = decal_no_texture;
    std::uint32_t normal_slot = decal_no_texture;
    std::uint32_t orm_slot = decal_no_texture;

    [[nodiscard]] bool operator==(const DecalLook&) const = default;
};

// The record for the decal whose box `world` places. Values are clamped to
// their ranges and non-finite ones replaced by the defaults. nullopt when
// the matrix is degenerate (a zero scale axis, non-finite) or not affine:
// such a decal covers nothing.
[[nodiscard]] std::optional<DecalGpu> make_decal_gpu(const glm::mat4& world, const DecalLook& look);

// ---- CPU reference of lib/decal.slang ---------------------------------------

// Box coordinates of world point `p` ([-0.5, 0.5]³ inside).
[[nodiscard]] glm::vec3 decal_local(const DecalGpu& d, const glm::vec3& p);
[[nodiscard]] bool decal_inside(const glm::vec3& local);
// Texture coordinates of a box point: u = x + 0.5, v = z + 0.5.
[[nodiscard]] glm::vec2 decal_uv(const glm::vec3& local);
// The box's world +X axis (texture u) and +Y axis (toward the projector),
// unit length.
[[nodiscard]] glm::vec3 decal_axis_u(const DecalGpu& d);
[[nodiscard]] glm::vec3 decal_axis_n(const DecalGpu& d);
// 1 while unit surface normal `n` faces the projector within the start
// angle, 0 past the end angle (smoothstep between), 0 facing away.
[[nodiscard]] float decal_angle_fade(const DecalGpu& d, const glm::vec3& n);
// The fade toward the box's top and bottom faces at box height `local_y`.
[[nodiscard]] float decal_edge_fade(const DecalGpu& d, float local_y);
// The distance fade for a camera at `camera` (distance to the nearest point
// of the box): 1 near, 0 past fade distance; 1 without one.
[[nodiscard]] float decal_distance_fade(const DecalGpu& d, const glm::vec3& camera);
// The tangent-space normal `ts` (+Z out of the surface) of a decal, moved
// onto the surface whose unit normal is `n`: the frame is built around `n`
// with its tangent the decal's u axis projected into the surface plane, so
// the decal's bumps follow the surface's own normal (and its normal map)
// instead of replacing it; a mirrored box flips the bitangent.
[[nodiscard]] glm::vec3 decal_reorient_normal(const DecalGpu& d, const glm::vec3& n,
                                              const glm::vec3& ts);

// The texture-space footprint of pixel `pixel` (of `extent` pixels) whose
// surface point is `p` with unit geometric normal `n`: the derivatives of
// the decal's uv along screen x and y (columns), from the rays through the
// neighbouring pixel centres hitting the surface's plane (Igehy 1999).
// `inv_view_proj` maps NDC (y down, depth 0..1) to world. A ray nearly
// parallel to the plane is limited to `max_footprint` uv units.
struct DecalUvGradients {
    glm::vec2 ddx{0.0F};
    glm::vec2 ddy{0.0F};
};
[[nodiscard]] DecalUvGradients decal_uv_gradients(const DecalGpu& d, const glm::mat4& inv_view_proj,
                                                  glm::vec2 pixel, glm::vec2 extent,
                                                  const glm::vec3& p, const glm::vec3& n,
                                                  float max_footprint = 1.0F);

// The cull's result for one decal (decal_cull.slang): culled (empty rect)
// when the box lies outside the view frustum or past its fade distance;
// otherwise the pixel rectangle its corners project to (the whole screen
// when the box reaches behind the camera), clamped to the screen, its NDC
// depth range and its distance fade.
[[nodiscard]] DecalBoundsGpu decal_screen_bounds(const DecalGpu& d, const glm::mat4& view_proj,
                                                 glm::vec2 extent, const glm::vec3& camera);
[[nodiscard]] bool decal_bounds_empty(const DecalBoundsGpu& b);

// ---- the frame's list --------------------------------------------------------

struct DecalCandidate {
    DecalGpu      gpu{};
    std::int32_t  sort_order = 0;
    std::uint32_t sequence = 0; // entity order, the tie-break
};

// The view a frame's decals are drawn in: with it, select_decals drops the
// decals the GPU cull would drop anyway (outside the frustum; decal_screen_bounds
// is the same test) before the cap, so the budget is spent on decals that
// can be seen.
struct DecalView {
    glm::mat4 view_proj{1.0F}; // as the GBuffer was drawn (jittered)
    glm::vec2 extent{1.0F};    // render extent, pixels
};

// The frame's decals in draw order, as indices into `candidates`: those past
// their fade distance (and, with `view`, outside its frustum) are dropped, at
// most `max_count` remain (the nearest to `camera` when there are more),
// sorted by (sort_order, sequence), so later entries draw on top.
[[nodiscard]] std::vector<std::uint32_t> select_decals(std::span<const DecalCandidate> candidates,
                                                       const glm::vec3& camera,
                                                       std::size_t max_count = decal_max_count,
                                                       const DecalView* view = nullptr);

} // namespace engine::renderer
