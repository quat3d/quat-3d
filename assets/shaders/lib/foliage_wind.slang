// foliage_wind.slang — foliage wind bending (ROADMAP R14.2).
//
// Operation-for-operation twin of the CPU reference in
// src/renderer/foliage_wind.cpp (engine/renderer/foliage_wind.hpp explains
// the model: Sousa, GPU Gems 3 ch. 16 main + detail bending, with a
// cantilever deflection shape and a natural-frequency sway after Zioma,
// GPU Gems 3 ch. 6). Tests compare the two; keep them in step.
//
// Every pass that rasterises bending geometry (GBuffer, shadow casters, pick)
// moves its vertices with foliage_wind_position(), and the velocity target
// evaluates it again with last frame's model, wind and time.

// Mirrors engine::renderer::FoliageWindDraw (64 bytes): one draw's wind shape
// in its object space.
public struct FoliageWindDraw {
    public float4 root;    // xyz root, w = height above it
    public float4 up;      // xyz up (one height unit), w = crown radius
    public float4 bend;    // x bend, y sway, z sway frequency (Hz), w branch amplitude
    public float4 flutter; // x leaf flutter amplitude, y wave rate (Hz), zw unused

    public bool moves() {
        return root.w > 0.0 && (bend.x > 0.0 || bend.w > 0.0 || flutter.x > 0.0);
    }
}

// Mirrors engine::renderer::InstanceWind (32 bytes), written per instance by
// foliage_wind.slang (FoliageWindPass): the wind at the instance's root, xy =
// horizontal velocity (world X, Z; m/s at the reference height), z = gust,
// w = wrapped wind time (s); this frame's and last frame's.
public struct InstanceWind {
    public float4 current;
    public float4 previous;
}

// "No wind" draw index (the passes push it for draws that do not bend).
public static const uint FOLIAGE_WIND_NONE = 0xFFFFFFFFu;

static const float FW_TAU = 6.28318530718;
static const float FW_REFERENCE_SPEED_INV = 0.1;  // 1 / k_foliage_wind_reference_speed
static const float FW_MAX_DEFLECTION = 0.5;       // k_foliage_max_deflection
static const float FW_MAX_WIND_FACTOR = 3.0;      // k_foliage_max_wind_factor
static const float4 FW_WAVE_RATES = float4(1.975, 0.793, 0.375, 0.193);
static const float3 FW_LEAF_PHASE = float3(1.31, 1.73, 1.17);
static const float3 FW_BRANCH_PHASE = float3(0.71, 0.37, 0.53);
static const float FW_CROSS_RATE = 1.37;
static const float FW_CROSS_SHARE = 0.5;
static const float FW_PROFILE_HEIGHT = 0.66;

// engine::weather::wind_profile (neutral log law, z0 = 0.03 m, reference
// 10 m, clamped to [1.5 z0, 150 m]).
public float foliage_wind_profile(float height) {
    const float z0 = 0.03;
    const float h = clamp(height, 1.5 * z0, 150.0);
    return log(h / z0) / log(10.0 / z0);
}

public float foliage_instance_phase(float3 root_world) {
    return dot(root_world.xz, float2(0.1031, 0.0713)) +
           0.5 * sin(dot(root_world.xz, float2(0.371, -0.293)));
}

public float foliage_smooth_wave(float x) {
    const float t = abs(frac(x + 0.5) * 2.0 - 1.0);
    return t * t * (3.0 - 2.0 * t) * 2.0 - 1.0;
}

public float foliage_bend_shape(float x) {
    return x * x * (6.0 - 4.0 * x + x * x) * (1.0 / 3.0);
}

// The world position of `object_pos` of an instance with `model`, moved by
// `wind` (one half of an InstanceWind) as `draw` describes.
public float3 foliage_wind_position(FoliageWindDraw draw, float4x4 model, float3 object_pos,
                                    float4 wind) {
    const float3 p = mul(model, float4(object_pos, 1.0)).xyz;
    if (!draw.moves()) return p;

    const float3 root = mul(model, float4(draw.root.xyz, 1.0)).xyz;
    const float3 up_v = mul((float3x3)model, draw.up.xyz);
    const float scale = length(up_v);
    if (!(scale > 0.0)) return p;
    const float3 up = up_v / scale;
    const float height = draw.root.w * scale;
    const float radius = draw.up.w * scale;

    float3 d = p - root;
    const float h = dot(d, up);
    const float x = clamp(h / height, 0.0, 1.0);
    const float r = length(d - up * h);

    const float3 v = float3(wind.x, 0.0, wind.y) * foliage_wind_profile(FW_PROFILE_HEIGHT * height);
    const float3 vt = v - up * dot(v, up);
    const float u = length(vt);
    const float3 dir = u > 1.0e-4 ? vt / u : float3(0.0, 0.0, 0.0);
    const float3 across = cross(up, dir);
    const float speed = u * FW_REFERENCE_SPEED_INV;
    const float detail = min(speed, FW_MAX_WIND_FACTOR);
    const float t = wind.w;
    const float phase = foliage_instance_phase(root);

    const float3 rel = d / scale; // the plant's frame: equal for every part
    const float leaf_phase = phase + dot(rel, FW_LEAF_PHASE);
    const float branch_phase = phase + dot(rel, FW_BRANCH_PHASE) / draw.up.w;
    const float base = t * draw.flutter.y;
    const float leaf_wave = foliage_smooth_wave((base + leaf_phase) * FW_WAVE_RATES.x) +
                            foliage_smooth_wave((base + leaf_phase) * FW_WAVE_RATES.y);
    const float branch_wave = foliage_smooth_wave((base + branch_phase) * FW_WAVE_RATES.z) +
                              foliage_smooth_wave((base + branch_phase) * FW_WAVE_RATES.w);
    const float reach = clamp(r / radius, 0.0, 1.0);
    const float branch_atten = reach * reach * x;
    const float leaf_atten = clamp(x * 4.0, 0.0, 1.0);
    d += up * (draw.flutter.x * scale * detail * leaf_atten * leaf_wave);
    d += (up + dir * 0.5) * (draw.bend.w * scale * detail * branch_atten * branch_wave);

    float mean = draw.bend.x * speed * speed;
    mean = mean / (1.0 + mean / FW_MAX_DEFLECTION);
    const float sway = draw.bend.y;
    const float w = FW_TAU * draw.bend.z * t;
    const float along = clamp(mean * (1.0 + sway * sin(w + FW_TAU * phase)), -FW_MAX_DEFLECTION,
                              FW_MAX_DEFLECTION);
    const float crossing = clamp(mean * sway * FW_CROSS_SHARE *
                                     sin(w * FW_CROSS_RATE + FW_TAU * (phase + 0.25)),
                                 -FW_MAX_DEFLECTION, FW_MAX_DEFLECTION);
    const float tip = height * foliage_bend_shape(x);
    const float len = length(d);
    float3 bent = d + (dir * along + across * crossing) * tip;
    const float bent_len = length(bent);
    if (bent_len > 1.0e-6) bent *= len / bent_len;
    return root + bent;
}
