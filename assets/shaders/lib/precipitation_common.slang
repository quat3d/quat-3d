// precipitation_common.slang — precipitation on the GPU (ROADMAP R13.2).
//
// Operation-for-operation mirror of the CPU references in
// engine/weather/precipitation.hpp (src/weather/precipitation.cpp: the
// particle record, hashing, microphysics, the toroidal camera volume and the
// per-particle step) and engine/weather/rain_occlusion.hpp
// (src/weather/rain_occlusion.cpp: the rain-occlusion map frame and the
// stateless splash lattice). Keep them in step; tests compare the two.
// Layouts mirror engine::renderer::PrecipitationFrameGpu
// (precipitation_pass.hpp).
//
// MoltenVK: nothing here takes the frame block by value (that would copy
// its matrix arrays out of the constant buffer). Callers pass the float4
// members they need, matrices column by column (precip_cols).

import int_mod; // euclid_mod (window_cell)

// engine::weather::PrecipitationParticle (std430, 32 bytes).
public struct PrecipParticle {
    public float3 position;
    public uint   state; // bit 0 = snow flake, bits 1.. = generation
    public float3 velocity;
    public float  diameter_mm;
}

// engine::renderer::PrecipitationFrameGpu (std140, 704 bytes).
public struct PrecipFrame {
    public float4 view_proj[4];     // world -> clip (jittered)
    public float4 inv_view_proj[4]; // clip -> world
    public float4 view[4];          // world -> view
    public float4 inv_proj[4];      // clip -> view
    public float4 camera;           // xyz position, w = dt (0: paused)
    public float4 camera_velocity;  // xyz m/s, w = streak exposure s
    public float4 sun_direction;    // xyz toward the sun, w the HDR pre-exposure (R22.2.1)
    public float4 sun_color;        // rgb x intensity x cloud transmission
    public float4 screen;           // width, height, 1 / width, 1 / height
    public float4 layer_centre[2];  // xyz box centre; w: [0] haze ramp end m, [1] mid layer coverage
    public float4 layer_half[2];    // xyz half extents, w drawn size scale
    public uint4  layer_range;      // base 0, active 0, base 1, active 1
    public float4 micro;            // snow share, melt, rain lambda, snow lambda
    public float4 motion;           // wind factor, flutter m/s, time s (wrapped), intensity
    public float4 wind_rect;        // WindFieldOutput rect; w = 1 with a wind texture
    public float4 wind_mean;        // xyz mean wind m/s (reference height)
    public float4 occ_view_proj[4]; // rain-occlusion map world -> clip
    public float4 occ_origin;       // xyz top-plane centre, w half extent m
    public float4 occ_u;            // xyz axis, w depth range m
    public float4 occ_v;            // xyz axis, w depth bias (map units)
    public float4 occ_fall;         // xyz fall direction, w resolution
    public int4   splash_cell;      // xy first world cell of the lattice window, z seed, w slots
    public float4 splash;           // rain cycles, snow cycles, rate, snow share
    public float4 look;             // rain opacity, snow size multiplier, splash opacity, far sheets
    public float4 far;              // haze extinction /m, haze ramp start m, sheet opacity, mean fall m/s
    public float4 ambient;          // rgb sky irradiance / pi (fallback), w = 1: sample the cube
    public uint4  seeds;            // layer 0 seed, layer 1 seed, frame index, flags
}

public static const float PRECIP_TWO_PI = 6.28318530718;
public static const float PRECIP_GRAVITY = 9.81;
public static const float DROP_MIN_MM = 0.5;
public static const float DROP_MAX_MM = 6.0;
public static const float FLAKE_MIN_MM = 1.0;
public static const float FLAKE_MAX_MM = 14.0;
public static const float FLAKE_PER_MELTED = 4.0; // flake / melted-equivalent diameter
public static const float SPLASH_CELL_M = 0.5;
public static const uint  SPLASH_GRID = 96; // engine::weather::k_splash_grid

// A glm column-major matrix applied column by column.
public float4 precip_cols(float4 c0, float4 c1, float4 c2, float4 c3, float4 v) {
    return c0 * v.x + c1 * v.y + c2 * v.z + c3 * v.w;
}

// The step's per-layer inputs (copied member by member from the frame).
public struct LayerStep {
    public float3 centre;
    public float3 half;
    public float4 micro; // snow share, melt, rain lambda, snow lambda
    public float  dt;
    public uint   seed;
}

// The rain-occlusion map's frame (engine::weather::RainOcclusionFrame).
public struct OccFrame {
    public float4 origin; // xyz top-plane centre, w half extent m
    public float4 u;      // xyz axis, w depth range m
    public float4 v;      // xyz axis, w depth bias (map units)
    public float4 fall;   // xyz fall direction, w resolution
}

public uint precip_hash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

public float precip_random01(uint seed, uint index, uint gen, uint stream) {
    uint h = precip_hash(precip_hash(index ^ precip_hash(seed ^ (gen * 0x9E3779B9u))) + stream);
    return float(h >> 8u) * (1.0 / 16777216.0);
}

public bool precip_is_flake(PrecipParticle p) { return (p.state & 1u) != 0u; }
public uint precip_generation(PrecipParticle p) { return p.state >> 1u; }

public float sample_diameter(float lambda, float u, float min_mm, float max_mm) {
    float lo = exp(-lambda * min_mm);
    float hi = exp(-lambda * max_mm);
    float q = lo - saturate(u) * (lo - hi);
    return clamp(-log(max(q, 1e-30)) / lambda, min_mm, max_mm);
}

public float drop_terminal_velocity(float d) { return max(9.65 - 10.3 * exp(-0.6 * d), 0.3); }

public float flake_terminal_velocity(float d, float melt) {
    return 0.8 * pow(max(d, 0.1), 0.16) * (1.0 + 1.5 * saturate(melt));
}

public float particle_fall_speed(PrecipParticle p, float melt) {
    return precip_is_flake(p) ? flake_terminal_velocity(p.diameter_mm, melt)
                              : drop_terminal_velocity(p.diameter_mm);
}

float wrap_axis(float v, float centre, float half) {
    float width = 2.0 * half;
    float rel = v - (centre - half);
    return centre - half + (rel - floor(rel / width) * width);
}

public float3 wrap_into_volume(float3 p, float3 c, float3 h) {
    return float3(wrap_axis(p.x, c.x, h.x), wrap_axis(p.y, c.y, h.y), wrap_axis(p.z, c.z, h.z));
}

// engine::weather::respawn_particle.
public PrecipParticle respawn_particle(LayerStep l, uint index, uint gen, bool initial) {
    float u0 = precip_random01(l.seed, index, gen, 0);
    float u1 = precip_random01(l.seed, index, gen, 1);
    float u2 = precip_random01(l.seed, index, gen, 2);
    float u3 = precip_random01(l.seed, index, gen, 3);
    float u4 = precip_random01(l.seed, index, gen, 4);
    bool flake = u3 < l.micro.x;
    PrecipParticle p;
    p.state = (gen << 1u) | (flake ? 1u : 0u);
    p.diameter_mm = flake ? FLAKE_PER_MELTED * sample_diameter(l.micro.w, u4, FLAKE_MIN_MM / FLAKE_PER_MELTED,
                                                               FLAKE_MAX_MM / FLAKE_PER_MELTED)
                          : sample_diameter(l.micro.z, u4, DROP_MIN_MM, DROP_MAX_MM);
    float fall = particle_fall_speed(p, l.micro.y);
    float3 c = l.centre;
    float3 h = l.half;
    float drop = initial ? u1 * 2.0 * h.y : u1 * min(fall * l.dt, 2.0 * h.y);
    p.position = float3(c.x + (u0 * 2.0 - 1.0) * h.x, c.y + h.y - drop, c.z + (u2 * 2.0 - 1.0) * h.z);
    p.velocity = float3(0.0, -fall, 0.0);
    return p;
}

// ---- Rain-occlusion map (engine::weather::RainOcclusionFrame) -------------

// World -> map (u, v in [0, 1], depth along the fall in [0, 1]).
public float3 occlusion_to_map(OccFrame f, float3 world) {
    float3 d = world - f.origin.xyz;
    float inv = 0.5 / f.origin.w;
    return float3(dot(d, f.u.xyz) * inv + 0.5, dot(d, f.v.xyz) * inv + 0.5,
                  dot(d, f.fall.xyz) / f.u.w);
}

public float3 occlusion_from_map(OccFrame f, float3 m) {
    float span = 2.0 * f.origin.w;
    return f.origin.xyz + f.u.xyz * ((m.x - 0.5) * span) + f.v.xyz * ((m.y - 0.5) * span) +
           f.fall.xyz * (m.z * f.u.w);
}

// The map's depth at map coordinates `uv` (inside the map).
public float occlusion_depth(OccFrame f, Texture2D<float> map, float2 uv) {
    uint res = uint(f.fall.w);
    uint2 px = min(uint2(uv * float(res)), uint2(res - 1, res - 1));
    return map.Load(int3(int2(px), 0));
}

// True when `world` is under cover (deeper along the fall than the map's
// first surface by more than the bias); false outside the map.
public bool rain_occluded(OccFrame f, Texture2D<float> map, float3 world) {
    float3 m = occlusion_to_map(f, world);
    if (any(m.xy < 0.0) || any(m.xy >= 1.0)) {
        return false;
    }
    return m.z > occlusion_depth(f, map, m.xy) + f.v.w;
}

// ---- Splashes (engine::weather splash lattice) ------------------------------

float splash_cell_random(int2 cell, uint cycle, uint seed, uint stream) {
    uint h = precip_hash(precip_hash(precip_hash(uint(cell.x) ^ precip_hash(seed)) + uint(cell.y)) +
                         cycle * 31u + stream);
    return float(h >> 8u) * (1.0 / 16777216.0);
}

int window_cell(int b, int s) {
    int g = int(SPLASH_GRID);
    return b + euclid_mod(s - b, g); // s - b may be negative (lib/int_mod.slang)
}

// engine::weather::splash_window_fade: the share of a cell's splashes shown,
// 1 near the window's centre, falling radially to 0 before its edge.
static const float SPLASH_FADE_START = 0.45; // engine::weather::k_splash_fade_start
static const float SPLASH_FADE_END = 0.95;   // engine::weather::k_splash_fade_end
public float splash_window_fade(int2 cell, int2 base) {
    float half = float(SPLASH_GRID) * 0.5;
    float2 c = float2(cell - base) + 0.5 - half;
    return 1.0 - smoothstep(SPLASH_FADE_START, SPLASH_FADE_END, length(c) / half);
}

// engine::weather::layer_edge: a layer's normalised cylindrical distance
// (horizontal off its axis over the half width, or height off its centre
// over the half height, whichever is larger).
public float layer_edge(float3 p, float3 centre, float3 half) {
    float3 d = p - centre;
    return max(length(d.xz) / half.x, abs(d.y) / half.y);
}

static const float LAYER_FADE_START = 0.7;  // engine::weather::k_layer_fade_start
static const float LAYER_FADE_END = 0.95;   // engine::weather::k_layer_fade_end

// engine::weather::particle_layer_fade: the near layer (0) fades out over its
// fade band, the mid layer (1) fades in over that band and out over its own.
public float particle_layer_fade(uint layer, float3 p, float3 near_centre, float3 near_half,
                                 float3 mid_centre, float3 mid_half) {
    float in_near = smoothstep(LAYER_FADE_START, LAYER_FADE_END, layer_edge(p, near_centre, near_half));
    if (layer == 0u) {
        return 1.0 - in_near;
    }
    return in_near * (1.0 - smoothstep(LAYER_FADE_START, LAYER_FADE_END, layer_edge(p, mid_centre, mid_half)));
}

// engine::weather::far_sheet_weight: what the particle layers leave of the
// near layer's coverage at a sheet point.
public float far_sheet_weight(float3 q, float3 near_centre, float3 near_half, float3 mid_centre,
                              float3 mid_half, float mid_coverage) {
    float n = particle_layer_fade(0u, q, near_centre, near_half, mid_centre, mid_half);
    float m = particle_layer_fade(1u, q, near_centre, near_half, mid_centre, mid_half);
    return saturate(1.0 - n - mid_coverage * m);
}

// engine::weather::haze_optical_depth: extinction x the integral of
// smoothstep(start, end, s) over s = 0..d.
public float haze_optical_depth(float d, float extinction, float start, float end) {
    if (!(d > start)) {
        return 0.0;
    }
    float width = end - start;
    if (d >= end) {
        return extinction * (0.5 * width + (d - end));
    }
    float t = (d - start) / width;
    return extinction * width * t * t * t * (1.0 - 0.5 * t);
}

public int2 splash_cell(uint slot, int2 base) {
    return int2(window_cell(base.x, int(slot % SPLASH_GRID)), window_cell(base.y, int(slot / SPLASH_GRID)));
}

// Whether the cell's splashes are snow puffs (the falling mix's share).
public bool splash_is_puff(int2 cell, uint seed, float snow_share) {
    return splash_cell_random(cell, 0u, seed, 5u) < snow_share;
}

// engine::weather::splash_of: x = active (0 / 1), y = age 0..1, zw = lattice
// point (world XZ); `random` = per-splash variation.
public float4 splash_of(int2 cell, float cycles, float rate, uint seed, out float random) {
    float phase = splash_cell_random(cell, 0u, seed, 0u);
    float t = cycles + phase;
    float cycle_f = floor(t);
    uint cycle = uint(int(cycle_f));
    float age = t - cycle_f;
    bool active = splash_cell_random(cell, cycle, seed, 1u) < rate;
    float2 jitter = float2(splash_cell_random(cell, cycle, seed, 2u), splash_cell_random(cell, cycle, seed, 3u));
    float2 point = (float2(cell) + jitter) * SPLASH_CELL_M;
    random = splash_cell_random(cell, cycle, seed, 4u);
    return float4(active ? 1.0 : 0.0, age, point);
}
