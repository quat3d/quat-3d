// pick.slang — the entity-pick targets (render.pick, ROADMAP A14.1, #333).
//
// The pick pass redraws the frame's opaque geometry into a small region (the
// pixel or rectangle being picked) through an off-centre projection, with
// the same programs, instances, levels of detail and alpha tests as the
// GBuffer, so what it reports is what the user sees. It writes which surface
// covers each pixel (an id), that surface's world normal and its eye-space
// depth (clip w). The CPU places the point on the pixel's ray at that depth
// in double precision (engine/renderer/pick.hpp): unprojecting the depth
// target far from the origin loses decimetres in float.

// What covers the pixel: 0 nothing, 1.. an instance of the frame's
// instanced draw list (its index + 1), or one of the reserved ids below.
public static const uint k_pick_none = 0u;
public static const uint k_pick_terrain = 0xFFFFFFFEu;

public struct PickOut {
    public uint   id     : SV_Target0;
    // xyz: world-space surface normal toward the viewer side; w: eye-space
    // depth (the clip position's w: distance along the view axis for a
    // perspective projection, 1 for an orthographic one).
    public float4 normal : SV_Target1;
}
