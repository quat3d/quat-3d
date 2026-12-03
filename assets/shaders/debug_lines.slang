// debug_lines.slang — debug overlay lines (issue #277): collider wireframes,
// the navmesh, skeleton bones and patrol routes, drawn over the final LDR
// image after tonemapping. That is the image the editor viewport shows and
// render.screenshot captures, so overlays appear in both and in non-editor
// builds. Drawing after TAA and exposure keeps the colours exact and the
// lines free of temporal ghosting.
//
// Each segment is expanded to a screen-space quad from the vertex id (six
// vertices per segment, no vertex buffer), so the line width does not depend
// on the wideLines feature (absent on MoltenVK). The edges are feathered over
// one pixel for antialiasing.
//
// Occlusion: the fragment compares its view depth with the scene depth (the
// GBuffer's, at render resolution). Hidden parts are drawn faintly rather
// than discarded (hidden-line style), so a collider inside a mesh stays
// readable while its visible edges stand out. The comparison is in linear
// view depth with a small relative bias, so lines lying on a surface (a box
// collider fitted to a crate) don't flicker between the two states.

import instancing; // vertex_index(): Vulkan VertexIndex (no DrawParameters)

// engine::renderer DebugLineFrameGpu (std140).
struct LineFrame {
    float4 view_proj[4]; // world -> clip, unjittered, glm columns
    float4 extent;       // xy output extent (pixels), zw 1 / extent
    float4 depth;        // xy depth (render) extent, z P[2][2], w P[3][2]
    float4 style;        // x half width px, y feather px, z hidden alpha, w 1 = orthographic
}

// engine::renderer DebugLineGpu: a.xyz, a.w = rgba bits (r | g<<8 | b<<16 | a<<24);
// b.xyz, b.w unused.
struct Segment {
    float4 a;
    float4 b;
}

ConstantBuffer<LineFrame>  g_frame;
StructuredBuffer<Segment>  g_segments;
Texture2D                  g_depth; // scene depth, [0, 1] standard Z (far = 1)

struct VsOut {
    float4 clip       : SV_Position;
    float4 color      : COLOR0;
    float  edge       : TEXCOORD0; // signed distance from the line centre (pixels)
    float  view_depth : TEXCOORD1; // clip w: view-space distance (perspective)
}

float4 mul_cols4(float4 cols[4], float4 v) {
    return cols[0] * v.x + cols[1] * v.y + cols[2] * v.z + cols[3] * v.w;
}

float4 unpack_rgba(uint c) {
    return float4(float(c & 0xFFu), float((c >> 8u) & 0xFFu), float((c >> 16u) & 0xFFu),
                  float(c >> 24u)) / 255.0;
}

[shader("vertex")]
VsOut vertex_main() {
    const uint id = vertex_index();
    const uint corner = id % 6u;
    const Segment s = g_segments[id / 6u];

    VsOut o;
    o.color = unpack_rgba(asuint(s.a.w));
    o.edge = 0.0;
    float4 ca = mul_cols4(g_frame.view_proj, float4(s.a.xyz, 1.0));
    float4 cb = mul_cols4(g_frame.view_proj, float4(s.b.xyz, 1.0));
    // Clip the segment to just in front of the eye: the screen-space
    // expansion below divides by w. Wholly behind: a degenerate quad.
    const float near_w = 1e-4;
    if (ca.w < near_w && cb.w < near_w) {
        o.clip = float4(0.0, 0.0, 2.0, 1.0); // beyond the far plane: clipped
        o.view_depth = 0.0;
        return o;
    }
    if (ca.w < near_w) ca = lerp(ca, cb, (near_w - ca.w) / (cb.w - ca.w));
    if (cb.w < near_w) cb = lerp(cb, ca, (near_w - cb.w) / (ca.w - cb.w));

    const float2 half_extent = 0.5 * g_frame.extent.xy;
    const float2 pa = ca.xy / ca.w * half_extent;
    const float2 pb = cb.xy / cb.w * half_extent;
    const float2 d = pb - pa;
    const float len = length(d);
    const float2 dir = len > 1e-6 ? d / len : float2(1.0, 0.0);
    const float2 normal = float2(-dir.y, dir.x);

    // Two triangles: (a-, b-, b+) and (a-, b+, a+).
    const bool at_b = corner == 1u || corner == 2u || corner == 4u;
    const float side = (corner == 2u || corner == 4u || corner == 5u) ? 1.0 : -1.0;
    const float half_width = g_frame.style.x + g_frame.style.y;
    // Widen across by the half width plus the feather, and lengthen by the
    // feather so the ends fade like the sides.
    const float2 offset_px = normal * side * half_width + dir * (at_b ? 1.0 : -1.0) * g_frame.style.y;
    float4 c = at_b ? cb : ca;
    c.xy += offset_px / half_extent * c.w;
    o.clip = c;
    o.edge = side * half_width;
    o.view_depth = c.w;
    return o;
}

// Whether the scene hides this fragment of the line.
bool occluded(float4 frag, float view_depth) {
    const float2 uv = frag.xy * g_frame.extent.zw;
    const int2 size = int2(g_frame.depth.xy);
    const int2 p = clamp(int2(uv * g_frame.depth.xy), int2(0, 0), size - 1);
    const float scene_z = g_depth.Load(int3(p, 0)).r;
    if (scene_z >= 1.0) return false; // sky: nothing in front
    if (g_frame.style.w > 0.5) {
        // Orthographic: depth is linear in [0, 1].
        return frag.z > scene_z + 1e-4;
    }
    // Perspective [0, 1] depth: view distance = P32 / (z + P22) (also for an
    // infinite far plane, where P22 = -1).
    const float denom = scene_z + g_frame.depth.z;
    if (abs(denom) < 1e-9) return false;
    const float scene_depth = g_frame.depth.w / denom;
    return view_depth > scene_depth * 1.002 + 0.02;
}

[shader("fragment")]
float4 fragment_main(VsOut v) : SV_Target {
    const float half_width = g_frame.style.x + g_frame.style.y;
    // Full coverage inside the core, a one-feather ramp to zero at the edge.
    const float coverage = saturate((half_width - abs(v.edge)) / max(g_frame.style.y, 1e-3));
    float alpha = v.color.a * coverage;
    if (occluded(v.clip, v.view_depth)) alpha *= g_frame.style.z;
    // The target stores display-encoded (sRGB) values: the colour is too.
    return float4(v.color.rgb, alpha);
}
