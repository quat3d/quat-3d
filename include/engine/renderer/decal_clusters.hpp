#pragma once

// Clustered decals for forward-shaded surfaces (ROADMAP R24.2): the CPU
// reference of decal_cluster_cull.slang and lib/forward_decal.slang.
//
// The deferred decals (R24.1, decal.hpp) paint the GBuffer, which
// transparent and glass surfaces never write. For those, the frame's decals
// are binned into the same froxels as the lights (R10.1, light_clusters.hpp):
// every cluster gets the decals whose box overlaps its view-space AABB, in
// draw order, and the forward pass applies its fragment's cluster list to the
// surface before shading — the approach of id Tech 6 (Sousa, Geffroy and
// Wronski, "The devil is in the details: idTech 666", SIGGRAPH 2016 Advances
// in Real-Time Rendering), which bins lights, decals and probes into one
// clustered structure (Olsson, Billeter and Assarsson, "Clustered Deferred
// and Forward Shading", HPG 2012).
//
// Binning test: the decal box is an arbitrary parallelepiped (an affine
// matrix may shear it), the cluster bound an axis-aligned box. The
// separating-axis test over both boxes' face normals and the nine cross
// products of their edge directions is exact for two convex polyhedra
// (Gottschalk, Lin and Manocha, "OBBTree", SIGGRAPH 1996; Ericson,
// "Real-Time Collision Detection", 2005, section 4.4.1): a box is binned
// only into clusters it touches, so a long thin decal along a wall does not
// fill every cluster its bounding sphere would.

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "engine/renderer/decal.hpp"
#include "engine/renderer/light_clusters.hpp"

namespace engine::renderer {

// Capacity of the compact cluster -> decal index list: an average of 32
// decals per cluster (432 KiB). The lists lie in cluster order (a cluster's
// offset is the sum of every earlier cluster's untruncated count), so past
// the capacity it is always the same clusters that lose entries: the first
// clusters keep their lists, the one that straddles the end keeps a prefix,
// the rest are empty (pack_cluster_decal_lists). decal_cluster_pack.slang
// reads the capacity from the bound buffer's length.
inline constexpr std::uint32_t max_cluster_decal_indices = cluster_count * 32;

// Words of per-cluster decal mask decal_cluster_cull.slang writes: one bit
// per decal (lib/decal_cluster.slang DECAL_CLUSTER_MASK_WORDS).
inline constexpr std::uint32_t decal_cluster_mask_words = decal_max_count / 32;
static_assert(decal_cluster_mask_words * 32 == decal_max_count,
              "the cluster masks hold whole words");

// A decal box in view space: its centre and its three full edge vectors
// (the box columns; the box spans centre ± edges / 2).
struct DecalViewBox {
    glm::vec3 centre{0.0F};
    glm::vec3 edges[3]{};
};

[[nodiscard]] DecalViewBox decal_view_box(const DecalGpu& d, const glm::mat4& view);

// The largest gap between the box and `aabb` along any separating-axis
// candidate, in view-space units (axes are normalised): > 0 when they are
// disjoint, <= 0 when they overlap. Degenerate cross products (parallel
// edges) are skipped; the face axes cover those cases.
[[nodiscard]] float decal_box_separation(const DecalViewBox& box, const ClusterAabb& aabb);

[[nodiscard]] inline bool decal_box_overlaps(const DecalViewBox& box, const ClusterAabb& aabb) {
    return decal_box_separation(box, aabb) <= 0.0F;
}

// CPU reference of decal_cluster_cull.slang: for every cluster, the indices
// of the decals (in `decals`' order, the draw order) whose box overlaps it.
// A decal whose `bounds` entry is empty (decal_bounds_empty: culled by the
// frustum or its fade distance) touches no cluster.
[[nodiscard]] std::vector<std::vector<std::uint32_t>>
assign_decals_to_clusters(const ClusterParams& params, std::span<const DecalGpu> decals,
                          std::span<const DecalBoundsGpu> bounds);

// The compact lists decal_cluster_offsets.slang and decal_cluster_pack.slang
// write: `grid` holds (offset, count) per cluster, `indices` the decal indices
// those ranges point into.
struct PackedClusterDecals {
    std::vector<std::uint32_t> grid;    // 2 x cluster_count
    std::vector<std::uint32_t> indices; // ranges of the stored lists, in cluster order
    std::uint32_t              requested = 0; // untruncated total

    [[nodiscard]] bool truncated() const { return indices.size() < requested; }
};

// CPU reference of decal_cluster_offsets.slang and decal_cluster_pack.slang:
// `lists` (one per cluster, as assign_decals_to_clusters returns them) packed
// into at most `capacity` indices. A cluster's offset is the sum of the lists before it, whether or
// not they fit; it stores min(count, capacity - offset) entries (none once
// the offset reaches `capacity`).
[[nodiscard]] PackedClusterDecals
pack_cluster_decal_lists(std::span<const std::vector<std::uint32_t>> lists,
                         std::uint32_t capacity = max_cluster_decal_indices);

// ---- the forward apply (lib/forward_decal.slang) -----------------------------

// The surface a forward pass shades, before lighting.
struct ForwardDecalSurface {
    glm::vec3 albedo{1.0F};
    float     alpha = 1.0F;       // coverage (glTF BLEND alpha)
    float     roughness = 1.0F;
    float     metallic = 0.0F;
    glm::vec3 normal{0.0F, 1.0F, 0.0F}; // unit, world space, as the geometry faces
    float     transmission = 0.0F;      // KHR_materials_transmission factor
    glm::vec3 emission{0.0F};           // light the decals add (R24.3), HDR units
};

// What the decal's textures returned at the fragment (white, flat and 1 when
// it has none): albedo rgba, the tangent-space normal (+Z out), and the ORM
// texel.
struct ForwardDecalSamples {
    glm::vec4 albedo{1.0F};
    glm::vec3 normal_ts{0.0F, 0.0F, 1.0F};
    glm::vec4 orm{1.0F};
};

// The decal's opacity at world point `p` before its albedo texture's alpha:
// colour alpha × `distance_fade` (the cull's) × the angle fade × the edge
// fade; 0 outside the box. `two_sided` surfaces (glTF doubleSided) take the
// decal on whichever face looks at the projector: a sticker on a pane shows
// from both sides.
[[nodiscard]] float forward_decal_opacity(const DecalGpu& d, float distance_fade,
                                          const glm::vec3& p, const glm::vec3& normal,
                                          bool two_sided);

// The decal's uv derivatives along screen x and y from the fragment's world
// position derivatives (exact for the rasterised surface; each limited to
// `max_footprint` uv units).
[[nodiscard]] DecalUvGradients forward_decal_uv_gradients(const DecalGpu& d,
                                                          const glm::vec3& dpdx,
                                                          const glm::vec3& dpdy,
                                                          float max_footprint = 1.0F);

// Applies one decal to `s`, per its channel mask, at `opacity`
// (forward_decal_opacity) times its albedo texture's alpha. The albedo
// channel paints an opaque layer over the surface (Porter and Duff's
// "over"): coverage grows to alpha + a (1 - alpha), the colour is the
// premultiplied blend, and a transmissive surface transmits only where it
// is uncovered. Roughness, metallic and normal blend toward the decal's as
// in the deferred pass. The emissive channel adds the decal's emissive radiance
// x its albedo texture's rgb x the opacity to `s.emission` (as the deferred
// pass adds to the GBuffer's emissive). `two_sided` as for forward_decal_opacity. Returns
// false when nothing changed.
bool apply_forward_decal(ForwardDecalSurface& s, const DecalGpu& d, float opacity,
                         const ForwardDecalSamples& samples, bool two_sided);

} // namespace engine::renderer
