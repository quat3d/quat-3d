// weather_gbuffer.slang — the wet surface written into the GBuffer (R14.1,
// issues #202 / #255; WetLayer after R13.1).
//
// A fullscreen compute pass after every GBuffer writer (meshes, terrain,
// grass and its ground cover) and before GTAO, the screen-space reflections
// and the lighting. Each covered pixel runs through WetLayer
// (lib/weather_surface.slang): Lagarde's wet surfaces darken and gloss porous
// ground, and where water stands the surface becomes still water — its
// roughness, metal-free material and flat (rain-rippled) normal are written
// back, so the passes after it all see one surface. That is the
// deferred form of Lagarde, "Water drop 3b - Physically based wet surfaces"
// (2013), where the wet modification is part of building the GBuffer: SSR
// traces the puddle's mirror lobe and the bank, the trees and the hills show
// in it ("Water drop 2b - Dynamic rain and its effects", 2013), instead of
// the sky-only environment a dry, rough GBuffer would leave it.
//
// The share of standing water goes to its own R8 target for the lighting
// pass, which gives water its dielectric reflectance (f0 0.02, not in the
// GBuffer) and its own specular occlusion (the water is a plane above the
// ground the GTAO horizons and the depth normal describe).
//
// Whether ground is flat enough to hold water is judged on the geometric
// surface: on a bound terrain tile the tile's height-gradient normal (the
// grass generator judges its blades by the same normal, so a puddle has no
// blades in it and no mud holes either), elsewhere the depth buffer's.

import octahedral;
import depth_normal;
import weather_surface;

// std140; WeatherGBufferConstants in weather_gbuffer_pass.cpp.
struct WeatherGBufferConstants {
    float4 inv_view_proj[4]; // clip -> world (jittered, as the GBuffer was drawn)
    float4 camera_pos;       // xyz world camera position, w unused
    float4 weather;          // x wetness, y puddle water level, z ripple strength, w ripple time s
    // The rain-occlusion map's frame (RainOcclusionPass; as lighting.slang's).
    float4 rain_origin;      // xyz top-plane centre, w half extent m
    float4 rain_u;           // xyz axis, w depth range m
    float4 rain_v;           // xyz axis, w depth bias (map units)
    float4 rain_fall;        // xyz fall direction, w resolution
    float4 rain_misc;        // x map bound, yzw unused
    // The terrain tiles puddles follow (engine TerrainHeightTile; the grass
    // samples the same tiles the same way).
    float4 terrain_rect[4];  // xy origin XZ, z size m, w base y
    float4 terrain_info[4];  // x 1 / resolution, y metres per texel
    float4 terrain_misc;     // x tile count, y z: the tiles' influence fades out between
                             // these horizontal distances from the camera (m), w unused
}
ConstantBuffer<WeatherGBufferConstants> g_frame;

Texture2D                              g_depth;
[format("rgba8")] RWTexture2D<float4>  g_albedo;    // read-modify-write in place
// The normal goes to a new target (every pixel written; the frame reads it
// from here on): read-write access to an RG16F storage image is not portable
// (Metal's read-write textures have no two-channel formats).
Texture2D                              g_normal_in;
[format("rg16f")] RWTexture2D<float2>  g_normal;
[format("rgba8")] RWTexture2D<float4>  g_material;  // r metallic, g roughness, b occlusion, a coverage
[format("r8")]    RWTexture2D<float>   g_water;     // share of standing water (0 dry .. 1 open water)
// The rain-occlusion map (R13.2; read when rain_misc.x > 0.5): covered ground stays dry.
Texture2D<float>                       g_rain_occlusion;
// Terrain tiles (R32F heights, RGBA8 attributes; terrain_misc.x of them).
SamplerState                           g_terrain_sampler;
Texture2D                              g_terrain_height0;
Texture2D                              g_terrain_height1;
Texture2D                              g_terrain_height2;
Texture2D                              g_terrain_height3;
Texture2D                              g_terrain_attr0;
Texture2D                              g_terrain_attr1;
Texture2D                              g_terrain_attr2;
Texture2D                              g_terrain_attr3;

// The terrain under a pixel: what its shape says about water, and its
// geometric normal (meaningful where water.terrain > 0).
struct TerrainGround {
    GroundWater water;
    float3      normal;
}

// The terrain at `p` (#202): where the point lies on a bound tile's surface,
// that tile's concavity and flow, else no_ground_water() (a mesh above or
// beside the terrain, or ground past the tiles: the noise field). "On the
// surface" allows for depth precision (growing with distance) and for where
// the rendered triangles and the bilinear height sample disagree: by up to a
// quarter of the texel quad's twist, whichever diagonal splits it (N1).
// Toward the edge of the bound tiles' reach the terrain's shape fades out
// (terrain_misc.yz), so the field turns into the noise field over a distance
// band rather than along a tile edge (N2).
TerrainGround terrain_ground(float3 p) {
    TerrainGround out;
    out.water = no_ground_water();
    out.normal = float3(0.0, 1.0, 0.0);
    const uint count = uint(g_frame.terrain_misc.x);
    for (uint k = 0; k < count; ++k) {
        float2 uv;
        const float du = g_frame.terrain_info[k].x;
        if (!terrain_tile_uv(g_frame.terrain_rect[k], du, p.xz, uv)) {
            continue;
        }
        const float mpt = g_frame.terrain_info[k].y;
        const float ground = g_frame.terrain_rect[k].w +
                             sample_tile4(g_terrain_height0, g_terrain_height1, g_terrain_height2,
                                          g_terrain_height3, g_terrain_sampler, k, uv).r;
        const float3 n = terrain_tile_normal(g_terrain_height0, g_terrain_height1,
                                             g_terrain_height2, g_terrain_height3,
                                             g_terrain_sampler, k, uv, du, mpt);
        const float twist = terrain_tile_twist(g_terrain_height0, g_terrain_height1,
                                               g_terrain_height2, g_terrain_height3,
                                               g_terrain_sampler, k, uv, du);
        const float dist = length(p - g_frame.camera_pos.xyz);
        const float tolerance = 0.05 + 0.004 * dist + 0.25 * twist;
        float on = 1.0 - smoothstep(tolerance, 2.0 * tolerance, abs(p.y - ground));
        const float reach = length(p.xz - g_frame.camera_pos.xz);
        on *= 1.0 - smoothstep(g_frame.terrain_misc.y, g_frame.terrain_misc.z, reach);
        if (on <= 0.0) return out;
        out.water = ground_water_from_attributes(
            sample_tile4(g_terrain_attr0, g_terrain_attr1, g_terrain_attr2, g_terrain_attr3,
                         g_terrain_sampler, k, uv),
            on);
        out.normal = n;
        return out;
    }
    return out;
}

// The share of rain reaching `p` (1 without a rain-occlusion map).
float rain_open(float3 p, float3 n) {
    if (g_frame.rain_misc.x < 0.5) return 1.0;
    return rain_exposure(g_rain_occlusion, g_frame.rain_origin, g_frame.rain_u, g_frame.rain_v,
                         g_frame.rain_fall, p, n);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint width = 0;
    uint height = 0;
    g_water.GetDimensions(width, height);
    if (tid.x >= width || tid.y >= height) {
        return;
    }
    const int2 coord = int2(tid.xy);
    const uint2 size = uint2(width, height);
    const float4 mat = g_material[coord];
    const float2 encoded = g_normal_in.Load(int3(coord, 0)).xy;
    if (mat.a < 0.5) { // background
        g_normal[coord] = encoded;
        g_water[coord] = 0.0;
        return;
    }
    const float depth = g_depth.Load(int3(coord, 0)).r;
    const float3 p = world_from_depth_cols(g_frame.inv_view_proj, coord, size, depth);
    const float3 v = normalize(g_frame.camera_pos.xyz - p);
    const float4 albedo = g_albedo[coord];

    ShadingSurface s;
    s.albedo = albedo.rgb;
    s.normal = oct_decode(encoded);
    s.metallic = mat.r;
    s.roughness = mat.g;
    s.dielectric_f0 = 0.04;
    s.transmission = 0.0;
    s.hidden = 0.0;
    s.hidden_lift = 0.0;
    s.snow = 0.0;
    s.water = 0.0;

    const float level = g_frame.weather.y;
    WetLayer wet;
    // R13.2: under cover in the rain-occlusion map the surface stays dry.
    wet.wetness = g_frame.weather.x * rain_open(p, s.normal);
    wet.water = 0.0;
    wet.ripples = 0.0;
    wet.time = g_frame.weather.w;
    wet.ground = no_ground_water();
    wet.flat_normal_y = s.normal.y;
    if (level > 0.0) {
        // The geometric surface: the terrain's where the pixel lies on it,
        // else the depth buffer's.
        const TerrainGround t = terrain_ground(p);
        const float3 geometric =
            depth_geometric_normal(g_depth, g_frame.inv_view_proj, coord, size, depth, p, v, s.normal);
        const float3 flat_n = normalize(lerp(geometric, t.normal, t.water.terrain));
        // The rain reaching the water, judged on the same surface as the grass.
        const float open = rain_open(p, flat_n);
        wet.water = level * open;
        wet.ripples = g_frame.weather.z * open;
        wet.ground = t.water;
        wet.flat_normal_y = flat_n.y;
    }
    apply_surface_layer(wet, s, p);

    g_water[coord] = s.water;
    // Dry pixels keep the normal bit for bit (no decode / encode round trip).
    g_normal[coord] = s.water > 0.0 ? oct_encode(s.normal) : encoded;
    if (wet.wetness <= 0.0 && s.water <= 0.0) {
        return; // dry: the albedo and material stay bit for bit as drawn
    }
    g_albedo[coord] = float4(s.albedo, albedo.a);
    g_material[coord] = float4(s.metallic, s.roughness, mat.b, mat.a);
}
