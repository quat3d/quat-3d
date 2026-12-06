#pragma once

// Per-view instance culling (ROADMAP R6 / R9.4) — the data contract shared by
// the GPU cull pass (instance_cull.slang, InstanceCuller) and its CPU
// reference here, which the tests compare the GPU against.
//
// The frame's instanced draw list is culled on the GPU once per view (the
// camera, and each sun-shadow cascade). Every instance of every draw is
// tested against the view; the survivors' instance indices are compacted
// into the view's visible list, inside the draw's own range
// [first_instance, first_instance + instance_count), and each submesh of the
// draw gets a VkDrawIndexedIndirectCommand whose firstInstance is the start
// of that range and whose instanceCount is the number of survivors. Vertex
// shaders read `instances[visible[InstanceIndex]]` (lib/instancing.slang).
//
// The tests, per instance and view (cull_accepts):
//   * the instance's world bounding sphere (the mesh's object-space sphere
//     through the instance's model matrix, radius scaled by the largest axis
//     scale) against the view's six inward planes. A cascade's planes come
//     from its fitted view-projection (computed on the GPU by csm_setup, so
//     the cascade views are only resolvable on the GPU in a live frame); its
//     near plane is pushed toward the sun by the cascade's caster reach
//     (GpuCascades::limits.y), the volume a pancaked caster can shadow from.
//   * shadow views with a receiver camera: the caster's shadow volume (its
//     sphere swept away from the sun across the cascade's depth) must reach
//     the slice of the camera frustum the cascade shades (its split range,
//     widened by the blend band into the previous cascade, and a filter
//     margin). Foliage around the camera no longer goes into the coarse
//     cascades whose slices start tens of metres away, although their
//     squares contain it. Exact for every receiver the camera can see (the
//     per-plane test of a swept sphere against a convex volume is
//     conservative); after Bittner et al. 2011, "Shadow Caster Culling for
//     Efficient Shadow Mapping" (I3D), the receiver-volume form without the
//     visibility mask;
//   * shadow views: the projected-size cull — a caster whose bounding
//     diameter covers fewer than `min_caster_texels` shadow texels of the
//     cascade is dropped (small foliage stops casting into far cascades,
//     where it would cover less than a texel and only alias);
//   * shadow views: the draw's caster distance (InstancedMesh::shadow_distance)
//     — a caster farther than that from the camera does not cast.
// Draws flagged never_cull (skinned meshes, whose bind-pose bounds do not
// hold the animated pose) pass every test.
//
// Levels of detail (R9.4.2, the contract in instance_lod.hpp): each survivor
// also gets a level, and in camera views possibly a crossfade between two.
// It is counted into one of its (view, draw)'s buckets — solid or fading,
// per level — and the visible list holds each bucket contiguously inside the
// draw's range, which has room for two entries per instance:
// [2 * first_instance, 2 * (first_instance + instance_count)). Per view and
// draw the commands are laid out as `lod_count` levels of `submesh` commands
// for the solid buckets, then the same for the fading ones; each half is
// compacted (non-empty levels first) and has its own draw count, so the
// passes draw the solid half with their plain pipelines and the fading half
// with the dithered ones. The pass runs four steps: reset the counters, cull
// (test, select, count, history), finalize (bucket offsets, commands, draw
// counts) and scatter (write the visible entries at their offsets).
//
// Plane extraction: Gribb & Hartmann 2001, "Fast Extraction of Viewing
// Frustum Planes from the World-View-Projection Matrix". The pass structure
// (compaction into per-draw ranges, indirect arguments per view) follows
// Haar & Aaltonen 2015, "GPU-Driven Rendering Pipelines" (SIGGRAPH Advances).

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/instance_lod.hpp"

namespace engine::renderer {

// The camera plus one view per cascade.
inline constexpr std::uint32_t max_cull_views = 1 + max_cascades;
// Instances per cull workgroup (one chunk of one draw per workgroup).
inline constexpr std::uint32_t cull_chunk_size = 64;

// One draw as the cull shader reads it; mirrors CullDraw in
// instance_cull.slang (64 bytes, std430).
struct CullDrawGpu {
    glm::vec4     local_sphere{0.0F}; // object-space bounds: xyz centre, w radius
    std::uint32_t first_instance = 0; // instance array index (visible range at twice it)
    std::uint32_t instance_count = 0;
    std::uint32_t first_command = 0;  // into each view's commands; ranges at half of it
    std::uint32_t command_count = 0;  // 2 * lod_count * submeshes (solid, then fading)
    float         shadow_distance = 0.0F; // shadow views: max caster distance, 0 = unlimited
    std::uint32_t flags = 0;              // cull_draw_* bits
    float         lod_bias = 0.0F;        // levels: size scaled by 2^-bias
    std::uint32_t lod_count = 1;          // the mesh's levels (1..max_instance_lods)
    std::uint32_t first_chunk = 0;        // the draw's first entry in the chunk list
    std::uint32_t chunk_count = 0;        // its entries (consecutive)
    std::uint32_t source = 0;             // cull_source_*: which array its records are in
    std::uint32_t pad = 0;
};
static_assert(sizeof(CullDrawGpu) == 64, "must match instance_cull.slang CullDraw");

inline constexpr std::uint32_t cull_draw_never_cull = 1U; // always visible in every view
inline constexpr std::uint32_t cull_source_list = 0U;     // the list's instances (g_instances)
inline constexpr std::uint32_t cull_source_gpu = 1U;      // the list's GPU array (g_gpu_instances)

// One workgroup's work; mirrors uint4 g_chunks in instance_cull.slang: up to
// cull_chunk_size instances of draw `draw`, the draw's instance slots
// [first_instance + local, + live) (decisions, visible range), whose records
// are `live` consecutive ones of the draw's source array from `source_first`.
// A CPU draw's chunks tile its range (source_first == first_instance + local);
// a GPU-sourced draw's chunks tile each of its runs (InstanceRun), so its
// records may be scattered while its slots stay one range.
struct CullChunkGpu {
    std::uint32_t draw = 0;
    std::uint32_t local = 0;
    std::uint32_t source_first = 0;
    std::uint32_t live = 0;
};
static_assert(sizeof(CullChunkGpu) == 16, "must match instance_cull.slang g_chunks (uint4)");

// The chunks of draw `draw_index`, appended to `out`: one per cull_chunk_size
// instances of a contiguous range (`runs` empty: source_first follows the
// slots), or of each run in turn.
void append_cull_chunks(std::uint32_t draw_index, std::uint32_t first_instance,
                        std::uint32_t instance_count, std::span<const InstanceRun> runs,
                        std::vector<CullChunkGpu>& out);

// One visible-list entry; mirrors VisibleInstance in lib/instancing.slang.
struct VisibleInstanceGpu {
    std::uint32_t index = 0;   // into the draw's instance array (the list's, or its GPU source)
    float         fade = 1.0F; // LOD crossfade (instance_lod.hpp LodEntry::fade)
};
static_assert(sizeof(VisibleInstanceGpu) == 8, "must match lib/instancing.slang VisibleInstance");

enum class CullViewKind : std::uint32_t {
    planes = 0,  // the view's own planes (camera)
    cascade = 1, // sun-shadow cascade `cascade` of the GpuCascades buffer
    all = 2,     // keep everything (culling disabled)
};

// One view; mirrors CullView in instance_cull.slang (112 bytes, std140).
struct CullViewGpu {
    std::array<glm::vec4, 6> planes{}; // kind planes: inward, normalised (world units)
    std::uint32_t kind = 0;            // CullViewKind
    std::uint32_t cascade = 0;         // kind cascade: which cascade
    float         min_caster_texels = 0.0F; // kind cascade: projected-size threshold (diameter)
    // LOD size scale: kind planes, P11 of the projection (negative:
    // orthographic, size = radius * -lod_scale); kind cascade, 1 / the
    // reference height in pixels; 0 = always LOD 0.
    float         lod_scale = 0.0F;
};
static_assert(sizeof(CullViewGpu) == 112, "must match instance_cull.slang CullView");

// The cull dispatch's constants; mirrors CullParams in instance_cull.slang
// (std140, 736 bytes).
struct CullParamsGpu {
    glm::vec4     camera{0.0F}; // xyz camera position (caster distance)
    std::uint32_t view_count = 0;
    std::uint32_t chunk_count = 0;
    std::uint32_t draw_count = 0;
    std::uint32_t command_count = 0; // per view
    std::uint32_t instance_count = 0; // per view (visible list stride)
    std::uint32_t groups_x = 0;       // dispatch width (chunks fold into y beyond it)
    std::uint32_t has_receiver = 0;   // 1: cascade views test the receiver slices below
    float         receiver_margin_texels = 0.0F; // CullReceiver::margin_texels
    // The camera whose pixels receive the shadows: its four side planes
    // (inward, normalised) and its view depth as a plane (xyz forward, w
    // offset: depth(x) = dot(xyz, x) + w), the distance the cascades split.
    std::array<glm::vec4, 4> receiver_sides{};
    glm::vec4     receiver_depth{0.0F};
    // Levels (instance_lod.hpp): xyz the screen thresholds; params x
    // hysteresis, y shadow-view bias, z 1 when the draws read every command
    // of a half (no draw count: finalize zeroes the unused ones); info x history slots per view (0 =
    // none), y frame counter, z fade step (of lod_fade_full) in planes views, w 1 when
    // levels are enabled (lod.enabled).
    glm::vec4     lod_thresholds{0.0F};
    glm::vec4     lod_params{0.0F};
    glm::uvec4    lod_info{0U};
    std::array<CullViewGpu, max_cull_views> views{};
};
static_assert(sizeof(CullParamsGpu) == 736, "must match instance_cull.slang CullParams");

// Shadow-filter footprint around a receiver, in shadow texels of the
// cascade, that the receiver-slice test must keep casters for: the widest
// PCF / PCSS kernel (csm_max_filter_texels), the largest normal offset
// (CsmSettings::k_normal_bias), the bilinear compare tap, and one texel of
// the translucency map, which is `main_per_translucent_texel` shadow-map
// texels wide (shadow_map_size / translucent_shadow_map_size).
[[nodiscard]] constexpr float cull_receiver_margin_texels(float main_per_translucent_texel) {
    return csm_max_filter_texels + CsmSettings::k_normal_bias.max + 1.0F +
           main_per_translucent_texel;
}

// The receiver camera of shadow views (CullParamsGpu::receiver_*), from its
// unjittered view and projection.
struct CullReceiver {
    std::array<glm::vec4, 4> sides{};
    glm::vec4                depth{0.0F};
    float                    margin_texels = 0.0F; // cull_receiver_margin_texels()
};
[[nodiscard]] CullReceiver cull_receiver(const glm::mat4& view, const glm::mat4& projection,
                                         float margin_texels);

// A view resolved to what the per-instance test needs (CPU reference; the
// shader resolves cascade views the same way from the GPU-fitted buffer).
struct ResolvedCullView {
    std::array<glm::vec4, 6> planes{}; // inward, normalised; [4] is the near plane
    float near_extrude = 0.0F;  // the near plane's slack (caster reach toward the sun)
    float texel_world = 0.0F;   // shadow texel size, 0 = no projected-size cull
    float min_caster_texels = 0.0F;
    bool  shadow = false;       // apply the draws' caster distance
    bool  keep_all = false;
    float lod_scale = 0.0F;     // CullViewGpu::lod_scale
    bool  lod_cascade = false;  // size from texels (cascade) rather than the projection
    // Receiver slice (cascade views with a receiver camera).
    bool      has_receiver = false;
    CullReceiver receiver{};
    glm::vec2 slice{0.0F};      // view-depth range the cascade shades
    glm::vec3 away{0.0F};       // unit direction away from the sun
    float     sweep = 0.0F;     // how far a shadow can reach across the cascade
    float     margin = 0.0F;    // filter footprint around a receiver, world units
};

// Gribb-Hartmann planes of `view_proj` (Vulkan [0, 1] depth), inward,
// normalised: left, right, bottom, top, near, far.
[[nodiscard]] std::array<glm::vec4, 6> cull_frustum_planes(const glm::mat4& view_proj);

// The camera view (with its LOD size scale from the projection).
[[nodiscard]] CullViewGpu camera_cull_view(const glm::mat4& view_proj);
// Cascade `cascade` of the GPU cascade buffer (planes resolved on the GPU);
// LODs compare its texels against a screen `reference_height` pixels tall
// (0: always LOD 0).
[[nodiscard]] CullViewGpu cascade_cull_view(std::uint32_t cascade, float min_caster_texels,
                                            float reference_height = 0.0F);
// Everything visible.
[[nodiscard]] CullViewGpu keep_all_cull_view();

// Resolves `view` (cascade views against `cascades`, and `receiver`'s
// slices when given) for the CPU reference.
[[nodiscard]] ResolvedCullView resolve_cull_view(const CullViewGpu& view,
                                                 const GpuCascades& cascades,
                                                 const CullReceiver* receiver = nullptr);

// World bounding sphere (xyz centre, w radius) of `local` through `model`.
[[nodiscard]] glm::vec4 world_sphere(const glm::mat4& model, const glm::vec4& local);

// Whether an instance with world sphere `sphere` of a draw survives `view`.
[[nodiscard]] bool cull_accepts(const ResolvedCullView& view, const CullDrawGpu& draw,
                                const glm::vec4& sphere, const glm::vec3& camera);

// The caster-distance fade (R9.4.2): in shadow views, a caster of a draw
// with a shadow_distance fades out over the last
// shadow_fade_band(shadow_distance) metres before it stops casting, drawn
// with the same complementary dither as the LOD crossfade (its entry goes to
// its level's fading bucket). 1 = solid; the share is quantised as the
// kernel's entries are (lod_fade_full steps).
inline constexpr float shadow_fade_fraction = 0.1F; // of the distance
inline constexpr float shadow_fade_min_band = 1.0F; // metres
[[nodiscard]] float shadow_fade_band(float shadow_distance);
[[nodiscard]] float cull_shadow_fade(const ResolvedCullView& view, const CullDrawGpu& draw,
                                     const glm::vec4& sphere, const glm::vec3& camera);

// The LOD size of an instance with world sphere `sphere` in `view` (before
// the draw's bias), instance_lod.hpp; 0 when the view selects no levels.
[[nodiscard]] float cull_lod_size(const ResolvedCullView& view, const glm::vec4& sphere,
                                  const glm::vec3& camera);

// What a cull run reads besides views, draws and instances: the LOD
// settings and, for history, the frame counter and each instance's history
// key (instance_lod.hpp set_lod_key) and the views' history words.
struct CullLodInput {
    LodSettings   settings{};
    float         shadow_bias = 0.0F; // CsmSettings::lod_bias, cascade views
    std::uint32_t frame = 0;
};
// The fade step (of lod_fade_full) of a view: camera views fade, others switch.
[[nodiscard]] std::uint32_t cull_fade_step(const CullViewGpu& view, const LodSettings& settings);
// The kernel's LOD constants (CullParamsGpu lod_*) for `lod` with `slots`
// history slots per view (0 = no history).
void set_cull_lod_params(CullParamsGpu& params, const CullLodInput& lod, std::uint32_t slots);

// One visible entry: the instance-array index and its fade.
struct CullEntry {
    std::uint32_t index = 0;
    float         fade = 1.0F;
    friend bool operator==(const CullEntry&, const CullEntry&) = default;
};

// CPU reference of the whole pass. `out[v][d][b]` is bucket b
// (instance_lod.hpp solid_bucket / fading_bucket) of draw d in view v, in
// ascending slot order (the GPU fills the same set in arbitrary order).
// `instances[i]` is instance i's record (model + history key). `history`, if
// given, holds `slots` words per view: read as the previous frame's and
// updated in place, as the kernel does. `chunks` lists each draw's chunks
// (append_cull_chunks; empty: every draw's contiguous range), and the draws
// with source cull_source_gpu read their records from `gpu_instances`; an
// entry's index is the record's index in its draw's array, as the visible
// list holds it.
using CullBuckets = std::array<std::vector<CullEntry>, lod_bucket_count>;
[[nodiscard]] std::vector<std::vector<CullBuckets>>
reference_cull(std::span<const CullViewGpu> views, const GpuCascades& cascades,
               std::span<const CullDrawGpu> draws, std::span<const InstanceData> instances,
               const glm::vec3& camera, const CullReceiver* receiver = nullptr,
               const CullLodInput& lod = {}, std::span<std::uint32_t> history = {},
               std::uint32_t slots = 0, std::span<const CullChunkGpu> chunks = {},
               std::span<const InstanceData> gpu_instances = {});

// The surviving instance indices of each (view, draw), every bucket merged
// (ascending, an instance once): the visibility the LOD buckets split.
[[nodiscard]] std::vector<std::vector<std::vector<std::uint32_t>>>
reference_visible(const std::vector<std::vector<CullBuckets>>& buckets);

} // namespace engine::renderer
