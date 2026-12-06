// precipitation_draw.slang — precipitation's draw pass (ROADMAP R13.2,
// PrecipitationPass). Everything blends premultiplied (ONE,
// ONE_MINUS_SRC_ALPHA) into the lit HDR at the render extent, depth-tested
// read-only against the GBuffer depth (sampled in the same pass for soft
// edges). Entry points, in draw order:
//   vertex_far / fragment_far             full screen: distance haze and the
//                                         far rain / snow sheets;
//   vertex_bolt / fragment_bolt           lightning channel ribbons (emissive);
//   vertex_particles / fragment_particles rain streaks and snow flakes;
//   vertex_splash / fragment_splash       splash crowns and snow puffs.
// Every entry point also writes the reactive mask (SV_Target1, R8, blended
// MAX): how much the pixel's TAA history should be distrusted, since
// precipitation lands somewhere new every frame (taa.slang g_reactive).
// Models and citations: engine/renderer/precipitation_pass.hpp.

import precipitation_common;
import clustered_lights;
import instancing; // instance_index(): Vulkan InstanceIndex (includes firstInstance)
import probe_volume;
import gi_lookup;

ConstantBuffer<PrecipFrame>      g_frame;
StructuredBuffer<PrecipParticle> g_particles;
StructuredBuffer<float4>         g_bolt;      // per segment: a.xyz width, b.xyz brightness
Texture2D<float>                 g_occlusion; // rain-occlusion map depth
Texture2D<float>                 g_depth;     // scene depth (read-only attachment too)
TextureCube                      g_irradiance;
SamplerState                     g_sampler;
ConstantBuffer<ClusterParams>    g_cluster_params;
StructuredBuffer<GpuLight>       g_lights;
StructuredBuffer<uint2>          g_cluster_grid;
StructuredBuffer<uint>           g_cluster_indices;
// R15.2: the radiance cache (zeroed constants without one: covers nothing).
ConstantBuffer<ProbeVolumeConstants> g_gi_volume;
Texture2D                        g_gi_irradiance;
Texture2D                        g_gi_visibility;
Texture2D                        g_gi_probe_data;

// Mirrors engine::renderer PrecipitationDrawPush (16 bytes).
struct PushConstants {
    uint  layer;
    uint  count;
    float flash; // lightning brightness this frame
    uint  pad;
}
[[vk::push_constant]] PushConstants pc;

static const float INV_PI = 0.31830988618;
static const float RAIN_STREAK_WIDTH = 4.0; // drawn streak width / drop diameter
static const float4 HIDDEN = float4(2.0, 2.0, 2.0, 1.0); // outside the clip volume

struct VsOut {
    float4 position : SV_Position;
    float4 uv : TEXCOORD0;      // quad coordinates; zw per primitive
    float4 color : COLOR0;      // rgb radiance, a opacity
    float  view_depth : TEXCOORD1;
    nointerpolation uint kind : TEXCOORD2; // 0 drop, 1 flake / splash 0 rain, 1 puff
}

// ---- Shared helpers ------------------------------------------------------------

float4 to_clip(float3 p) {
    return precip_cols(g_frame.view_proj[0], g_frame.view_proj[1], g_frame.view_proj[2],
                       g_frame.view_proj[3], float4(p, 1.0));
}

float view_depth_of(float3 p) {
    return -precip_cols(g_frame.view[0], g_frame.view[1], g_frame.view[2], g_frame.view[3],
                        float4(p, 1.0)).z;
}

// Positive view distance of a depth-buffer sample at NDC xy.
float scene_view_depth(float2 ndc, float depth) {
    float4 v = precip_cols(g_frame.inv_proj[0], g_frame.inv_proj[1], g_frame.inv_proj[2],
                           g_frame.inv_proj[3], float4(ndc, depth, 1.0));
    return -v.z / v.w;
}

// World size of one pixel at view distance `d` (|inv_proj[1][1]| = tan(fov / 2):
// the Vulkan projection's y axis is flipped, so the element is negative).
float pixel_size_m(float d) {
    return 2.0 * d * abs(g_frame.inv_proj[1].y) * g_frame.screen.w;
}

OccFrame occ_frame() {
    OccFrame f;
    f.origin = g_frame.occ_origin;
    f.u = g_frame.occ_u;
    f.v = g_frame.occ_v;
    f.fall = g_frame.occ_fall;
    return f;
}

// Diffuse sky light for albedo 1 arriving from around `n`.
float3 sky_light(float3 n) {
    if (g_frame.ambient.w > 0.5) {
        return g_irradiance.SampleLevel(g_sampler, n, 0.0).rgb;
    }
    return g_frame.ambient.rgb;
}

// R15.2: diffuse light for albedo 1 around `n` at world position `p`: the
// radiance cache's indirect light where it covers `p` (drops, flakes and
// splashes under a roof edge or beside a wall), else the sky's. A particle
// has no viewer-facing surface, so no view bias.
float3 sky_light_at(float3 p, float3 n) {
    ProbeVolumeCache cache;
    cache.c = g_gi_volume;
    cache.irradiance_atlas = g_gi_irradiance;
    cache.visibility_atlas = g_gi_visibility;
    cache.probe_data = g_gi_probe_data;
    cache.linear_clamp = g_sampler;
    cache.history_only = false; // drawn after this frame's blend
    return gi_surface(cache, p, n, float3(0.0, 0.0, 0.0), sky_light(n)).irradiance;
}

// Light from the clustered point / spot lights at a world position.
float3 clustered_radiance(float3 world_pos) {
    float3 sum = float3(0.0, 0.0, 0.0);
    if (g_cluster_params.dims.w == 0) {
        return sum;
    }
    uint2 range = g_cluster_grid[cluster_index_of_world(g_cluster_params, world_pos)];
    for (uint k = 0; k < range.y; ++k) {
        GpuLight light = g_lights[g_cluster_indices[range.x + k]];
        float3 l;
        float3 radiance;
        if (light_incident(light, world_pos, l, radiance)) {
            sum += radiance;
        }
    }
    return sum;
}

// The HDR colour (premultiplied) and the reactive mask.
struct DrawOut {
    float4 color : SV_Target0;
    float4 reactive : SV_Target1;
}

// Every pass that writes light multiplies it by the HDR target's
// pre-exposure (R22.2.1, photometry.hpp); coverage (alpha) is unchanged.
DrawOut draw_out(float4 premultiplied, float reactive) {
    DrawOut o;
    o.color = float4(premultiplied.rgb * g_frame.sun_direction.w, premultiplied.a);
    o.reactive = float4(saturate(reactive), 0.0, 0.0, 0.0);
    return o;
}

// Corner (0..1, 0..1) of a two-triangle quad from vertex index 0..5.
float2 quad_corner(uint vid) {
    uint i = vid < 3u ? vid : vid - 2u;              // 0 1 2 | 1 2 3
    i = vid == 3u ? 1u : (vid == 4u ? 3u : i);
    i = vid == 5u ? 2u : i;
    return float2(float(i & 1u), float(i >> 1u));
}

// Fraction of the drop's light the scene's depth lets through (soft edges).
float soft_fade(float2 frag_xy, float depth, float metres) {
    float scene = g_depth.Load(int3(int2(frag_xy), 0));
    float2 ndc = frag_xy * g_frame.screen.zw * 2.0 - 1.0;
    return saturate((scene_view_depth(ndc, scene) - depth) / metres);
}

// ---- Far layer: haze + sheets ----------------------------------------------------

struct FarOut {
    float4 position : SV_Position;
}

[shader("vertex")]
FarOut vertex_far() {
    uint vid = vertex_index();
    float2 uv = float2(float((vid << 1u) & 2u), float(vid & 2u));
    FarOut o;
    o.position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    return o;
}

// Camera-centred sheets of distant rain (Tatarchuk 2006's layered rain;
// ToyShop draws it as scrolling cylinders around the camera). The radii grow
// geometrically (x1.37), so each sheet stands for the rain in an equal share
// of log distance; the first lies inside the near layer's fade band, where
// its weight (far_sheet_weight) is still 0, so the sheets take over from the
// particles continuously instead of starting at a radius (#668).
static const uint SHEETS = 9;
static const float SHEET_RADIUS[SHEETS] = { 8.0, 11.0, 15.0, 20.5, 28.0, 38.5, 52.5, 72.0, 98.5 };
// The pattern's scale in metres: 0.5 x (radius / 18 m)^0.6, so farther
// sheets are coarser in metres but finer on screen (a depth cue).
static const float SHEET_SCALE[SHEETS] = { 0.307, 0.372, 0.448, 0.541, 0.652, 0.789, 0.950, 1.149, 1.386 };

// One sheet's coverage at cylinder point (arc metres, height): rain streaks
// (columns of falling dashes) or snow dots, scrolling with the fall.
float sheet_pattern(float arc, float height, uint k, float snow, float px) {
    float scale = SHEET_SCALE[k];
    float fall = g_frame.far.w * g_frame.motion.z;
    float cw = (0.25 + snow * 0.35) * scale; // column width m
    float col = floor(arc / cw);
    float cx = frac(arc / cw);
    float r0 = precip_random01(k * 7919u + 13u, uint(int(col)), 0u, 0u);
    float r1 = precip_random01(k * 7919u + 13u, uint(int(col)), 0u, 1u);
    float r2 = precip_random01(k * 7919u + 13u, uint(int(col)), 0u, 2u);
    float y = (height + fall * (0.8 + 0.4 * r2)) / ((1.2 - snow * 0.8) * scale) + r0 * 7.0;
    float cell = floor(y);
    float fy = frac(y);
    float on = precip_random01(k * 31u + 3u, uint(int(col)), uint(int(cell)), 3u) < 0.35 ? 1.0 : 0.0;
    float thin = max(px / cw, 0.02 + snow * 0.25); // a line at least a pixel wide
    float across = saturate(1.0 - abs(cx - (0.2 + 0.6 * r1)) / thin);
    float along = snow > 0.5 ? saturate(1.0 - abs(fy - 0.5) * 4.0) : smoothstep(0.0, 0.4, fy) * (1.0 - fy);
    return on * across * along * min(1.0, cw * 0.5 / max(px, 1e-4));
}

[shader("fragment")]
DrawOut fragment_far(FarOut input) {
    float2 frag = input.position.xy;
    float depth = g_depth.Load(int3(int2(frag), 0));
    float2 ndc = frag * g_frame.screen.zw * 2.0 - 1.0;
    float4 wfar = precip_cols(g_frame.inv_view_proj[0], g_frame.inv_view_proj[1],
                              g_frame.inv_view_proj[2], g_frame.inv_view_proj[3],
                              float4(ndc, 1.0, 1.0));
    float3 camera = g_frame.camera.xyz;
    float3 dir = normalize(wfar.xyz / wfar.w - camera);
    bool sky = depth >= 1.0;
    float dist = 3000.0;
    if (!sky) {
        float4 w = precip_cols(g_frame.inv_view_proj[0], g_frame.inv_view_proj[1],
                               g_frame.inv_view_proj[2], g_frame.inv_view_proj[3],
                               float4(ndc, depth, 1.0));
        dist = length(w.xyz / w.w - camera);
    }
    float intensity = g_frame.motion.w;
    float snow = g_frame.micro.x;
    float3 sun_dir = g_frame.sun_direction.xyz;
    float3 haze_light = sky_light(float3(0.0, 1.0, 0.0)) +
                        g_frame.sun_color.rgb * INV_PI * (0.25 + 0.75 * pow(saturate(dot(dir, sun_dir)), 4.0));

    // Haze: Koschmieder extinction of the rain beyond the particles, ramped in
    // over the near layer's fade (engine::weather::haze_optical_depth: no
    // kink, so no ring on flat ground); on the sky only near the horizon
    // (precipitation shafts below the cloud base).
    float haze_end = g_frame.layer_centre[0].w;
    float haze = 1.0 - exp(-haze_optical_depth(dist, g_frame.far.x, g_frame.far.y, haze_end));
    if (sky) {
        haze *= saturate(1.0 - dir.y * 2.5);
    }
    float4 result = float4(haze_light * haze, haze);
    float sheet_alpha = 0.0;

    // Sheets in front of the scene, where the particles leave off.
    float h = length(dir.xz);
    if (g_frame.look.w > 0.5 && h > 1e-3) {
        float4 sheets = float4(0.0, 0.0, 0.0, 0.0);
        float3 light = snow > 0.5 ? (sky_light(float3(0.0, 1.0, 0.0)) + g_frame.sun_color.rgb * INV_PI) * 0.9
                                  : sky_light(-dir) * 0.85 + g_frame.sun_color.rgb * 0.5 *
                                        pow(saturate(dot(dir, sun_dir)), 8.0);
        [unroll]
        for (uint k = 0; k < SHEETS; ++k) {
            float tc = SHEET_RADIUS[k] / h;
            // Soft against the scene (as soft particles): a sheet fades out
            // over the last 30 % of its distance before a surface, so no line
            // is drawn where its cylinder meets the ground.
            float soft = saturate((dist - tc) / (0.3 * tc));
            if (soft <= 0.0) {
                continue;
            }
            float3 q = camera + dir * tc;
            float w = far_sheet_weight(q, g_frame.layer_centre[0].xyz, g_frame.layer_half[0].xyz,
                                       g_frame.layer_centre[1].xyz, g_frame.layer_half[1].xyz,
                                       g_frame.layer_centre[1].w);
            if (w <= 0.0) {
                continue;
            }
            float3 rel = q - camera;
            float arc = atan2(rel.z, rel.x) * SHEET_RADIUS[k];
            float px = pixel_size_m(tc);
            float m = sheet_pattern(arc, q.y, k, snow, px);
            // Covered here (a porch seen from under it): no sheet.
            if (m > 0.0 && rain_occluded(occ_frame(), g_occlusion, q)) {
                m = 0.0;
            }
            float a = m * g_frame.far.z * intensity * w * soft *
                      exp(-haze_optical_depth(tc, g_frame.far.x, g_frame.far.y, haze_end));
            sheets.rgb += light * a * (1.0 - sheets.a);
            sheets.a += a * (1.0 - sheets.a);
        }
        result = float4(sheets.rgb + result.rgb * (1.0 - sheets.a), sheets.a + result.a * (1.0 - sheets.a));
        sheet_alpha = sheets.a;
    }
    return draw_out(result, sheet_alpha * 2.0); // the haze is steady; the sheets scroll
}

// ---- Lightning bolt -------------------------------------------------------------

struct BoltOut {
    float4 position : SV_Position;
    float4 uv : TEXCOORD0;  // x across -1..1, y along, z core half-width (uv), w halo / core radiance
    float3 color : COLOR0;  // the core's emitted radiance
}

// The channel is a light source seen through rain: Allard's law, E = I T / d^2
// (CIE S 017 ILV; Middleton, Vision through the Atmosphere, 1952). Its direct
// light is attenuated by the full extinction T = exp(-sigma d); a light stays
// visible far beyond the Koschmieder range (defined for dark objects) because
// it is so much brighter than the background. The light the rain scatters out
// of the beam, 1 - T, reappears as a dim, wide halo around the channel.
static const float BOLT_RADIANCE = 3000.0;  // core, at full flash (HDR units, ~4000x a storm sky)
static const float BOLT_HALO = 0.004;       // halo peak per unit scattered light, relative to the core

[shader("vertex")]
BoltOut vertex_bolt() {
    uint vid = vertex_index();
    uint seg = instance_index();
    float4 a = g_bolt[seg * 2u];
    float4 b = g_bolt[seg * 2u + 1u];
    float2 c = quad_corner(vid);
    float3 p = lerp(a.xyz, b.xyz, c.y);
    float3 view_dir = normalize(p - g_frame.camera.xyz);
    float3 axis = normalize(b.xyz - a.xyz);
    float3 side = cross(axis, view_dir);
    side = length(side) > 1e-5 ? normalize(side) : float3(1.0, 0.0, 0.0);
    float d = length(p - g_frame.camera.xyz);
    float px = pixel_size_m(d);
    // Phone-wire AA (as for the rain streaks): a channel thinner than a
    // pixel is drawn one pixel wide with its radiance scaled by its coverage,
    // so its energy, and its bloom, do not depend on the resolution.
    float core_w = max(a.w, px);
    float coverage = a.w / core_w;
    float halo = max(core_w * 4.0, px * 6.0); // the quad's half-width
    float3 world = p + side * ((c.x * 2.0 - 1.0) * halo);
    BoltOut o;
    float4 clip = to_clip(world);
    // Beyond the far plane: drawn on the sky (depth just inside it).
    clip.z = min(clip.z, clip.w * 0.999999);
    o.position = clip;
    float t = exp(-g_frame.far.x * d);
    float core = pc.flash * b.w * BOLT_RADIANCE * coverage;
    o.uv = float4(c.x * 2.0 - 1.0, c.y, 0.5 * core_w / halo,
                  BOLT_HALO * (1.0 - t) / max(t, 1e-6));
    o.color = float3(0.78, 0.84, 1.0) * core * t;
    return o;
}

[shader("fragment")]
DrawOut fragment_bolt(BoltOut input) {
    float x = abs(input.uv.x);
    float core = input.uv.z;
    float profile = exp(-(x * x) / max(core * core, 1e-6));
    float glow = input.uv.w * exp(-3.0 * x * x);
    float3 radiance = input.color.rgb * (profile + glow);
    return draw_out(float4(radiance, 0.0), profile * 4.0 + min(glow, 0.25)); // additive (alpha 0)
}

// ---- Particles --------------------------------------------------------------------

// A per-particle shape phase (flake outline orientation).
float phase_of(PrecipParticle p) { return frac(p.diameter_mm * 7.31); }

[shader("vertex")]
VsOut vertex_particles() {
    uint vid = vertex_index();
    VsOut o;
    o.position = HIDDEN;
    o.uv = float4(0.0, 0.0, 0.0, 0.0);
    o.color = float4(0.0, 0.0, 0.0, 0.0);
    o.view_depth = 0.0;
    o.kind = 0u;
    uint layer = pc.layer;
    PrecipParticle p = g_particles[instance_index()];
    // engine::weather::particle_layer_fade: the mid layer takes over exactly
    // where the near volume fades out (their sum is 1 across the hand-over);
    // both fade out radially, to 0 before their volume's edge (#668).
    float fade = particle_layer_fade(layer, p.position, g_frame.layer_centre[0].xyz, g_frame.layer_half[0].xyz,
                                     g_frame.layer_centre[1].xyz, g_frame.layer_half[1].xyz);
    float3 camera = g_frame.camera.xyz;
    float dist = length(p.position - camera);
    fade *= smoothstep(0.3, 1.0, dist);
    if (fade <= 0.0 || rain_occluded(occ_frame(), g_occlusion, p.position)) {
        return o;
    }
    float d = max(view_depth_of(p.position), 0.05);
    float px = pixel_size_m(d);
    float scale = g_frame.layer_half[layer].w;
    float3 view_dir = (p.position - camera) / max(dist, 1e-4);
    float3 v_rel = p.velocity - g_frame.camera_velocity.xyz;
    float2 c = quad_corner(vid);
    float3 world;
    float3 rgb;
    float alpha;
    bool flake = precip_is_flake(p);
    float3 sun = g_frame.sun_color.rgb;
    float3 sun_dir = g_frame.sun_direction.xyz;
    float3 lights = clustered_radiance(p.position);
    if (!flake) {
        // A streak from where the drop was a shutter time ago to where it is.
        // Drawn wider than the drop (RAIN_STREAK_WIDTH): an oscillating,
        // defocused drop smears wider than its diameter, and true-width
        // streaks are invisible from a third-person camera.
        float width_m = p.diameter_mm * 1e-3 * scale * RAIN_STREAK_WIDTH;
        float width = max(width_m, px);
        float3 trail = v_rel * g_frame.camera_velocity.w;
        float len = max(length(trail), px * 2.0);
        float3 axis = length(trail) > 1e-6 ? -trail / length(trail) : float3(0.0, -1.0, 0.0);
        float3 side = cross(axis, view_dir);
        side = length(side) > 1e-5 ? normalize(side) : float3(1.0, 0.0, 0.0);
        world = p.position + axis * (len * c.y) + side * ((c.x - 0.5) * width);
        // Garg & Nayar: a drop's streak is as bright as the fraction of the
        // exposure it spends in a pixel (softened, ^1/4, so long streaks stay
        // readable); the width clamp moves coverage into alpha (phone-wire AA).
        float in_pixel = saturate((width_m + px) / (len + px));
        alpha = g_frame.look.x * (width_m / width) * pow(in_pixel, 0.25) * fade;
        // A drop refracts a wide view of the environment and glints toward
        // the sun when backlit.
        float forward = pow(saturate(dot(view_dir, sun_dir)), 8.0);
        rgb = sky_light_at(p.position, -view_dir) * 0.9 + sun * (0.03 + 0.6 * forward) +
              lights * 0.35;
        o.kind = 0u;
    } else {
        // A tumbling disc, a little stretched by the shutter.
        float size_m = p.diameter_mm * 1e-3 * g_frame.look.y * scale;
        // Pixel-sized (#669): never below 1.2 px (coverage then moves into
        // alpha), never above 4 px, so a flake next to the camera is a dot,
        // not a white disc. It fades in between 0.5 m and 2.5 m from the
        // camera (on top of the layer's own 0.3..1 m fade: the two stack,
        // which only thins flakes already inside a dot). Constants and the
        // CPU reference: engine/weather/snow_cover.hpp (flake_drawn_size,
        // flake_alpha).
        float size = clamp(size_m, px * 1.2, px * 4.0);
        float gen = float(precip_generation(p) & 1023u);
        float phase = precip_random01(7u, instance_index(), uint(gen), 0u) * PRECIP_TWO_PI;
        float spin = g_frame.motion.z * (1.0 + 2.0 * frac(phase)) + phase;
        float squash = 0.35 + 0.65 * abs(cos(g_frame.motion.z * 2.3 + phase * 1.7));
        float3 right = normalize(cross(view_dir, float3(0.0, 1.0, 0.0)) + float3(1e-5, 0.0, 0.0));
        float3 up = cross(right, view_dir);
        float2 q = c * 2.0 - 1.0;
        float2 r = float2(q.x * cos(spin) - q.y * sin(spin), q.x * sin(spin) + q.y * cos(spin));
        r.y *= squash;
        float3 trail = v_rel * g_frame.camera_velocity.w * 0.5;
        world = p.position + (right * r.x + up * r.y) * (0.5 * size) + trail * (c.y - 0.5);
        // Sub-pixel flakes keep their coverage linearly (not by area), so
        // the near snowfall reads at third-person distances.
        alpha = 0.9 * min(size_m / size, 1.0) * fade * smoothstep(0.5, 2.5, dist);
        // Lit, not glowing: the sky's (and the radiance cache's) light, the
        // sun with the forward-scattering lobe of ice crystals, scaled by
        // the flake's albedo (0.85, the snow's).
        float forward = pow(saturate(dot(view_dir, sun_dir)), 6.0);
        rgb = 0.85 * (sky_light_at(p.position, float3(0.0, 1.0, 0.0)) +
                      (sun * (0.5 + 1.0 * forward) + lights) * INV_PI);
        o.kind = 1u;
        o.uv.z = size / px; // pixels across
    }
    o.position = to_clip(world);
    o.uv.xy = c * 2.0 - 1.0;
    o.uv.w = phase_of(p);
    o.color = float4(rgb, alpha);
    o.view_depth = d;
    return o;
}

[shader("fragment")]
DrawOut fragment_particles(VsOut input) {
    float2 q = input.uv.xy;
    float a = input.color.a;
    if (input.kind == 0u) {
        // Across: a rounded profile; along (t = 0 at the drop, 1 at the
        // shutter's start): a soft head and a tail fading out.
        float t = q.y * 0.5 + 0.5;
        a *= saturate(1.0 - q.x * q.x) * smoothstep(0.0, 0.08, t) * (1.0 - 0.7 * t);
    } else {
        float r = length(q);
        float shape = 1.0;
        if (input.uv.z > 5.0) {
            // Big enough to see: a six-fold dendrite outline.
            float ang = atan2(q.y, q.x);
            shape = 0.55 + 0.45 * pow(abs(cos(3.0 * ang + input.uv.w * 6.28)), 0.6);
        }
        a *= saturate((shape - r) * max(input.uv.z, 2.0) * 0.5);
        a *= soft_fade(input.position.xy, input.view_depth, 0.3);
    }
    return draw_out(float4(input.color.rgb * a, a), a * 3.0);
}

// ---- Splashes and puffs ---------------------------------------------------------------

[shader("vertex")]
VsOut vertex_splash() {
    uint vid = vertex_index();
    VsOut o;
    o.position = HIDDEN;
    o.uv = float4(0.0, 0.0, 0.0, 0.0);
    o.color = float4(0.0, 0.0, 0.0, 0.0);
    o.view_depth = 0.0;
    o.kind = 0u;
    uint slot = instance_index();
    int2 cell = splash_cell(slot, g_frame.splash_cell.xy);
    uint seed = uint(g_frame.splash_cell.z);
    bool puff = splash_is_puff(cell, seed, g_frame.splash.w);
    // The field thins out with distance (engine::weather::splash_window_fade):
    // a cell splashes at the rate times its fade, so fewer splashes land far
    // away and none on the window's edge, with no ring where they stop (#668).
    float fade = splash_window_fade(cell, g_frame.splash_cell.xy);
    if (fade <= 0.0) {
        return o;
    }
    float random;
    float4 s = splash_of(cell, puff ? g_frame.splash.y : g_frame.splash.x, g_frame.splash.z * fade, seed, random);
    if (s.x < 0.5) {
        return o;
    }
    OccFrame f = occ_frame();
    float3 m = occlusion_to_map(f, float3(s.z, 0.0, s.w));
    if (any(m.xy < 0.0) || any(m.xy >= 1.0)) {
        return o;
    }
    float depth = occlusion_depth(f, g_occlusion, m.xy);
    if (depth >= 0.999) {
        return o; // nothing below to land on
    }
    float3 surface = occlusion_from_map(f, float3(m.xy, depth));
    float3 camera = g_frame.camera.xyz;
    float dist = length(surface - camera);
    float3 view_dir = (surface - camera) / max(dist, 1e-4);
    float3 right = normalize(cross(view_dir, float3(0.0, 1.0, 0.0)) + float3(1e-5, 0.0, 0.0));
    float size = puff ? 0.18 + 0.22 * random : 0.12 + 0.12 * random;
    float2 c = quad_corner(vid);
    float3 world = surface + right * ((c.x * 2.0 - 1.0) * size) + float3(0.0, c.y * size * 1.2 - 0.01, 0.0);
    o.position = to_clip(world);
    o.uv = float4(c.x * 2.0 - 1.0, c.y, s.y, random);
    float3 light = sky_light_at(surface, float3(0.0, 1.0, 0.0)) +
                   (g_frame.sun_color.rgb + clustered_radiance(surface)) * INV_PI;
    o.color = float4(light * (puff ? 0.9 : 0.7), g_frame.look.z);
    o.view_depth = view_depth_of(world);
    o.kind = puff ? 1u : 0u;
    return o;
}

[shader("fragment")]
DrawOut fragment_splash(VsOut input) {
    float2 q = input.uv.xy;    // x across -1..1, y up 0..1
    float age = input.uv.z;
    float a = 0.0;
    if (input.kind == 0u) {
        // A crown: droplets thrown up and out on parabolas, and the ring.
        [unroll]
        for (uint i = 0; i < 6; ++i) {
            float k = (float(i) + 0.5) / 6.0 * 2.0 - 1.0;
            float spread = 0.25 + 0.65 * age;
            float2 drop = float2(k * spread, 3.2 * age * (1.0 - age) * (0.6 + 0.4 * frac(input.uv.w * 13.0 + k)));
            float r = length((q - drop) * float2(1.0, 1.4));
            a = max(a, saturate(1.0 - r / 0.09));
        }
        float ring = exp(-pow((abs(q.x) - age * 0.9) / 0.08, 2.0)) * saturate(1.0 - q.y / 0.08);
        a = max(a, ring * 0.6) * (1.0 - age);
    } else {
        // A puff of kicked-up powder growing and fading.
        float r = length(float2(q.x, (q.y - 0.3 - 0.3 * age) * 1.4)) / (0.45 + 0.55 * age);
        a = saturate(1.0 - r) * (1.0 - age) * (1.0 - age) * 0.6;
    }
    a *= input.color.a * soft_fade(input.position.xy, input.view_depth, 0.05);
    return draw_out(float4(input.color.rgb * a, a), a * 2.0);
}
