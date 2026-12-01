// depth_normal.slang — world positions and the geometric (unperturbed) surface
// normal reconstructed from the depth buffer. The lighting pass tests
// reflections against it (R21 horizon occlusion); the weather GBuffer pass
// judges whether ground off the terrain is flat enough to hold water by it
// (R14.1), since a normal map's detail says nothing about where water lies.

import csm; // mul_cols

// World position of pixel `coord` (of `size`) at NDC depth `depth`, through
// the inverse of the view-projection used to rasterise (glm columns; it
// already carries the Vulkan clip-space Y flip).
public float3 world_from_depth_cols(float4 inv_view_proj[4], int2 coord, uint2 size,
                                    float depth) {
    float2 uv  = (float2(coord) + 0.5) / float2(size);
    float2 ndc = uv * 2.0 - 1.0;
    float4 clip = float4(ndc, depth, 1.0);
    float4 world = mul_cols(inv_view_proj, clip);
    return world.xyz / world.w;
}

// The geometric normal at pixel `coord` (depth `d`, world position `p`, unit
// view vector `v`). Each axis takes the neighbour whose depth is closer to
// this pixel's (no smearing across silhouettes; the screen edge uses the
// inner side), and the result faces the viewer. Falls back to `fallback`.
public float3 depth_geometric_normal(Texture2D depth, float4 inv_view_proj[4], int2 coord,
                                     uint2 size, float d, float3 p, float3 v, float3 fallback) {
    int2 last = int2(size) - 1;
    int2 cl = int2(max(coord.x - 1, 0), coord.y);
    int2 cr = int2(min(coord.x + 1, last.x), coord.y);
    int2 cu = int2(coord.x, max(coord.y - 1, 0));
    int2 cd = int2(coord.x, min(coord.y + 1, last.y));
    float dl = depth.Load(int3(cl, 0)).r;
    float dr = depth.Load(int3(cr, 0)).r;
    float du = depth.Load(int3(cu, 0)).r;
    float dd = depth.Load(int3(cd, 0)).r;
    bool right = coord.x == 0 || (coord.x < last.x && abs(dr - d) < abs(dl - d));
    bool down = coord.y == 0 || (coord.y < last.y && abs(dd - d) < abs(du - d));
    float3 px = right ? world_from_depth_cols(inv_view_proj, cr, size, dr) - p
                      : p - world_from_depth_cols(inv_view_proj, cl, size, dl);
    float3 py = down ? world_from_depth_cols(inv_view_proj, cd, size, dd) - p
                     : p - world_from_depth_cols(inv_view_proj, cu, size, du);
    float3 ng = cross(px, py);
    float len = length(ng);
    if (!(len > 1e-12)) {
        return fallback;
    }
    ng /= len;
    return dot(ng, v) < 0.0 ? -ng : ng;
}
