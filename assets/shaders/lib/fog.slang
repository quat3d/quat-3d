// fog.slang — froxel volumetric fog (ROADMAP R13.3).
//
// Wronski, "Volumetric Fog: Unified Compute Shader Based Solution to
// Atmospheric Scattering" (SIGGRAPH 2014 Advances) and Hillaire,
// "Physically Based and Unified Volumetric Rendering in Frostbite"
// (SIGGRAPH 2015 Advances): participating media are voxelised into a
// camera-aligned froxel grid (FOG_X x FOG_Y screen tiles x FOG_Z depth
// slices), lit per froxel (sun through the cascaded shadow map and the cloud
// shadow map, R10.1's clustered point / spot lights, the sky's ambient),
// filtered over time with a jittered sample position, then integrated
// front to back so any pixel reads its in-scattering and transmittance with
// one trilinear fetch at its distance.
//
// Media: an exponential height fog (constant below its base height) plus
// local fog volumes (box / ellipsoid, soft edges, their own density and
// albedo; scene FogVolume components). Coefficients are physical (1/m),
// scattering = extinction x albedo.
//
// Slices are spaced logarithmically with an offset, depth(w) = o ((far / o
// + 1)^w - 1) for w in [0, 1] (Unreal's volumetric-fog distribution): fine
// near the camera, never collapsing at distance 0. Depth is the distance
// along the view ray (m).

import atmosphere;
import hdr; // decode_ibl

public static const uint FOG_X = 160;
public static const uint FOG_Y = 90;
public static const uint FOG_Z = 64;
public static const float FOG_DEPTH_OFFSET_M = 2.0;
public static const uint FOG_MAX_VOLUMES = 256;
// A cluster whose volume list did not fit the index list
// (fog_volume_cull.slang) has this count: its froxels test every volume.
public static const uint FOG_BINS_OVERFLOW = 0xFFFFFFFFu;
// Without a grid, or beyond the clusters' far plane, a froxel tests at most
// the nearest this many volumes (the bound before binning, #212).
public static const uint FOG_UNBINNED_MAX_VOLUMES = 64;

// Per-frame fog values (std140, 320 bytes; engine::renderer::FogFrameGpu).
public struct FogFrame {
    public float4 inv_view_proj[4];  // clip -> world (render jitter removed), glm columns
    public float4 prev_view_proj[4]; // last frame world -> clip (render jitter removed)
    public float4 camera;            // xyz world (m), w far distance of the grid (m)
    public float4 prev_camera;       // xyz last frame's camera (m), w history valid (0/1)
    public float4 height_fog;        // x extinction /m at base, y falloff /m, z base height m, w anisotropy g
    public float4 albedo;            // rgb scattering albedo, w temporal blend (current weight)
    public float4 sun;               // xyz unit toward the light, w shadows (0 none, 1 CSM)
    public float4 sun_radiance;      // rgb light radiance (scene units), w cloud shadows (0/1)
    public float4 ambient;           // rgb flat ambient radiance, w local volume count
    public float4 jitter;            // xyz froxel jitter (0..1), w IBL intensity (0 = no cube)
    public float4 cloud_shadow_u;    // CloudShadowProjection
    public float4 cloud_shadow_v;
    public float4 atmosphere;        // w: the camera's radius (km, R27.4; 0 = reference height)
                                     // x: 1 = the light reaches the fog through the
                                     // transmittance LUT (as the lit surfaces do),
                                     // y pre-exposure, z pre-exposure / last frame's
    public float4 volume_bins;       // x: 1 = the volumes are binned into the clustered
                                     // grid (fog_volume_cull.slang), 0 = test them all; yzw unused
}

// One local fog volume (std430, 96 bytes; engine::renderer::FogVolumeGpu):
// rows of the world -> unit-volume transform (the box spans [-1, 1]³, the
// ellipsoid is the unit sphere), and its world bounding sphere (binning).
public struct FogVolumeGpu {
    public float4 row0;
    public float4 row1;
    public float4 row2;
    public float4 albedo_density; // rgb albedo, w extinction /m
    public float4 params;         // x shape (0 box, 1 ellipsoid), y edge fade (0..1), z height falloff /unit, w unused
    public float4 bounds;         // xyz world centre (m), w radius (m): conservative for both shapes
}

public float fog_depth(float w, float far_m) {
    return FOG_DEPTH_OFFSET_M * (pow(far_m / FOG_DEPTH_OFFSET_M + 1.0, w) - 1.0);
}

public float fog_w(float depth_m, float far_m) {
    return log2(max(depth_m, 0.0) / FOG_DEPTH_OFFSET_M + 1.0) /
           log2(far_m / FOG_DEPTH_OFFSET_M + 1.0);
}

// Extinction of the exponential height fog at height y.
public float height_fog_extinction(float4 height_fog, float y) {
    return height_fog.x * exp(-height_fog.y * max(y - height_fog.z, 0.0));
}

// Extinction (/m) of one local volume at world position `p`.
public float fog_volume_density(FogVolumeGpu v, float3 p) {
    float4 hp = float4(p, 1.0);
    float3 q = float3(dot(v.row0, hp), dot(v.row1, hp), dot(v.row2, hp));
    float inside = v.params.x > 0.5 ? 1.0 - length(q) : 1.0 - max(abs(q.x), max(abs(q.y), abs(q.z)));
    if (inside <= 0.0) return 0.0;
    float fade = v.params.y > 0.0 ? saturate(inside / v.params.y) : 1.0;
    float height = exp(-v.params.z * max(q.y + 1.0, 0.0));
    return v.albedo_density.w * fade * height;
}

// The integrated volume at screen uv and distance `depth_m`: rgb in-scattered
// radiance, a transmittance. Texel z holds the integral to the far boundary
// of slice z; in front of slice 0's boundary the value fades from "no fog".
public float4 sample_fog(Texture3D volume, SamplerState samp, float2 uv, float depth_m, float far_m) {
    float w = fog_w(min(depth_m, far_m), far_m);
    float tc = w - 0.5 / float(FOG_Z);
    float4 v = volume.SampleLevel(samp, float3(uv, max(tc, 0.5 / float(FOG_Z))), 0.0);
    float w0 = 1.0 / float(FOG_Z);
    if (w < w0) v = lerp(float4(0.0, 0.0, 0.0, 1.0), v, saturate(w / w0));
    return v;
}

// The sky's isotropic ambient radiance from the diffuse irradiance cube
// (which stores irradiance / pi, the radiance a white Lambertian surface
// reflects): the mean of the upper and lower hemispheres. The IBL maps keep
// their exponent in alpha (R22.2.1), so a night probe stores ~1 for ~1e-8.
public float3 fog_ambient(TextureCube irradiance, SamplerState samp, float3 flat, float intensity) {
    if (intensity <= 0.0) return flat;
    float3 up = decode_ibl(irradiance.SampleLevel(samp, float3(0.0, 1.0, 0.0), 0.0));
    float3 down = decode_ibl(irradiance.SampleLevel(samp, float3(0.0, -1.0, 0.0), 0.0));
    return flat + 0.5 * (up + down) * intensity;
}

// The exponential height fog's optical depth over a segment of `len` (m)
// whose height runs linearly from ya to yb (m), in closed form. The medium
// is height_fog_extinction: constant at and below the base height,
// exponential above it; a segment that crosses the base is split there, and
// each part is integrated in its own regime.
float height_fog_part(float4 height_fog, float ya, float yb, float len) {
    if (len <= 0.0) return 0.0;
    // A part is wholly at or below the base (constant density) or wholly
    // above it (exponential).
    if (max(ya, yb) <= height_fog.z) return height_fog.x * len;
    float rho = height_fog_extinction(height_fog, ya);
    float k_dy = height_fog.y * (yb - ya); // exponent change over the part
    if (abs(k_dy) < 1e-4) return rho * len * (1.0 - 0.5 * k_dy);
    return rho * len * (1.0 - exp(-k_dy)) / k_dy;
}

public float height_fog_depth_linear(float4 height_fog, float ya, float yb, float len) {
    if (height_fog.x <= 0.0 || len <= 0.0) return 0.0;
    float b = height_fog.z;
    if ((ya - b) * (yb - b) < 0.0) {
        float f = (b - ya) / (yb - ya);
        return height_fog_part(height_fog, ya, b, len * f) +
               height_fog_part(height_fog, b, yb, len * (1.0 - f));
    }
    return height_fog_part(height_fog, ya, yb, len);
}

// The exponential height fog's optical depth along a straight ray from
// height y0 in direction `dir_y` (the ray's vertical cosine) over [t0, t1]
// (m), in closed form, on a flat world: for the froxel grid's few km.
public float height_fog_optical_depth(float4 height_fog, float y0, float dir_y, float t0, float t1) {
    if (t1 <= t0) return 0.0;
    return height_fog_depth_linear(height_fog, y0 + dir_y * t0, y0 + dir_y * t1, t1 - t0);
}

// World height (m) of the point `t` (m) along a ray from a camera at world
// height `camera_y` and radius `camera_r` (km; 0 or less = the reference
// view height) with zenith cosine `mu`, on the curved planet (R27.4, #222):
// a ray that leaves the camera below level bottoms out at its tangent point
// and climbs again, where a flat world would take it ever deeper into the
// fog (a flat, fully fogged band between level and the true horizon from a
// camera kilometres up). sqrt(r^2 + q) - r in the cancellation-free form.
public float fog_curved_height(float camera_y, float camera_r, float mu, float t) {
    float r = (camera_r > 0.0 ? camera_r : ATMOS_VIEW_HEIGHT) * 1000.0;
    float q = t * (t + 2.0 * r * mu);
    return camera_y + q / (sqrt(max(r * r + q, 0.0)) + r);
}

// The optical depth over [t0, t1] (m) of a ray from the camera (as
// fog_curved_height), integrated exactly between the curved heights of the
// ends: for spans of a few km (the AP march's steps), where the height
// along the ray is linear to within centimetres.
public float height_fog_depth_curved(float4 height_fog, float camera_y, float camera_r, float mu,
                                     float t0, float t1) {
    return height_fog_depth_linear(height_fog, fog_curved_height(camera_y, camera_r, mu, t0),
                                   fog_curved_height(camera_y, camera_r, mu, t1), t1 - t0);
}

// The sun's transmittance through the air down to radius `r` (km from the
// planet's centre; 0 or less = the reference view height), 0 below the
// horizon. R27.4: the froxel fog evaluates it at each sample's altitude and
// the analytic fog at the camera's, as the aerial perspective volume lights
// its fog, so the three meet without a step at any camera altitude.
public float3 fog_sun_transmittance(Texture2D lut, SamplerState samp, float mu, float r) {
    float rr = r > 0.0 ? clamp(r, ATMOS_GROUND_RADIUS + 1e-4, ATMOS_TOP_RADIUS) : ATMOS_VIEW_HEIGHT;
    return sun_transmittance_above_ground(lut, samp, rr, mu);
}

// Radius (km) of world height `y` (m) for a camera at radius `camera_r` and
// world height `camera_y` (0 or less when unknown: the reference height).
public float fog_radius_at(float camera_r, float camera_y, float y) {
    return camera_r > 0.0 ? camera_r + (y - camera_y) * 0.001 : 0.0;
}

public float fog_hg_phase(float cos_theta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265358979 * pow(max(1.0 + g2 - 2.0 * g * cos_theta, 1e-6), 1.5));
}
