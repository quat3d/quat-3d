// weather_surface.slang — weather layers over the deferred surface (R13.1).
//
// Each GBuffer pixel is decoded into a ShadingSurface and run through the
// weather's surface layers. Layers implement ISurfaceLayer (Slang interfaces,
// no #ifdef variants). WetLayer runs in weather_gbuffer.slang, which writes
// the wet surface back into the GBuffer before GTAO, the screen-space
// reflections and the lighting read it (R14.1), so a puddle's mirror lobe is
// what SSR traces and the bank, the trees and the hills show in it. The
// lighting pass then applies SnowLayer, so snow lies on top of wet ground.
//
//   WetLayer   Sébastien Lagarde, "Water drop 3b - Physically based wet
//              surfaces" (2013): a porous surface soaks water and darkens
//              (diffuse x lerp(1, 0.2, porosity)) while its gloss rises toward
//              the water film's; porosity follows from the dry material
//              (rough dielectrics are porous, glossy ones and metals are
//              not). Where water accumulates (Lagarde's "flood" level) on flat
//              ground, a puddle height field below the water level turns the
//              surface into still water: flat normal, roughness of calm
//              water, the dielectric reflectance of water (f0 = 0.02), no
//              metal showing through. On terrain the field follows the
//              ground's hollows and drainage (R14.1, lib/standing_water.slang).
//              Whether ground is flat enough to hold water is judged on the
//              geometric surface (`flat_normal_y`), not on the normal-mapped
//              one, so the grass and the GBuffer agree on every puddle.
//   SnowLayer  Snow settles on upward-facing surfaces: coverage grows with
//              the accumulated amount and with height above a snowline that
//              descends as snow accumulates (the terrain's snowline, so the
//              weather's snow continues the terrain's own snow cap with the
//              same albedo and roughness). Facing up: the threshold on the
//              normal's y falls as coverage grows; value noise breaks the edge.
//              Snow also has depth (R13.2): a face lower above the bed beside
//              it than the snowpack is buried, whatever way it faces, and
//              shows the snow surface — a kerb or a step's riser disappears
//              under snow instead of drawing a bare line along the edge. The
//              bed comes from the rain-occlusion map, the depth-map view of
//              the top surfaces a snowpack lies on (Tatarchuk 2006).
//              Coverage is slope x bed x noise (engine/weather/snow_cover.hpp
//              is its CPU reference): slope is judged on the GBuffer normal, the bed term is
//              filtered over the occlusion map's texels (the tent of
//              rain_exposure: no stair-stepped edge, #311), and the edge has
//              a smoothstep thickness profile. The shaded normal keeps the
//              geometry's shading, so lit and shadowed faces differ, and gains
//              a low-frequency snow-surface relief; the depth buffer's
//              geometric normal fills the normal map's relief. The snow BRDF is a wrap
//              diffuse (Green, GPU Gems ch. 16, 2004; energy normalised) with
//              albedo 0.83-0.90 and a sparkle term (snow_sparkle).
//              Snow is optically thick next to a leaf or a grass blade: where
//              it covers a thin surface, that surface stops transmitting
//              (its diffuse transmission falls with the cover) and the snow's
//              albedo is what reflects. Water films do not change it.

__exported import standing_water;
import pcg; // pcg3d, unit_floats (bit-identical to engine::core::pcg3d) // puddle depth, shared with the grass (R14.1)

// The surface the lighting pass shades.
public struct ShadingSurface {
    public float3 albedo;
    public float3 normal;      // world, unit
    public float  metallic;
    public float  roughness;   // perceptual
    public float  dielectric_f0; // specular reflectance of the non-metal part (0.04)
    // KHR_materials_diffuse_transmission share of a thin surface (leaves,
    // grass blades; lib/diffuse_transmission.slang), 0 for opaque ones.
    public float  transmission;
    // R13.2: share of the GBuffer geometry a layer hides (snow burying a
    // step's riser). There the layer's surface is what is shaded, so terms
    // the lighting derives from the geometry (GTAO's bent normal, the depth
    // normal of horizon occlusion) give way to `normal`. 0 when nothing hides it.
    public float  hidden;
    // How far above the GBuffer point the hiding layer's surface lies (m,
    // world up): where the shaded surface really is, so visibility (the sun's
    // shadow lookup and contact march) is taken there, not under the snow.
    public float  hidden_lift;
    // R14.1: share of standing water on the surface (WetLayer; 0 dry .. 1
    // open still water). The water is its own geometry above the ground: its
    // flat (or rippled) surface replaces the ground's for the specular
    // occlusion terms. The GBuffer carries it to the lighting pass.
    public float  water;
    // #669: share of snow cover on the surface (SnowLayer): the lighting pass
    // gives it the wrap diffuse and the sparkle.
    public float  snow;
}

public interface ISurfaceLayer {
    void apply(inout ShadingSurface s, float3 world_pos);
}

public void apply_surface_layer<L : ISurfaceLayer>(L layer, inout ShadingSurface s,
                                                   float3 world_pos) {
    layer.apply(s, world_pos);
}

// Matches terrain.slang's snow so the weather's snow continues the terrain's.
public static const float3 SNOW_ALBEDO = float3(0.83, 0.86, 0.90);
public static const float  SNOW_ROUGHNESS = 0.55;
// How far the snowline descends at full accumulation (m).
public static const float SNOWLINE_DROP_M = 400.0;
// Depth of lying snow at full accumulation (m): a deep snowpack.
public static const float SNOW_DEPTH_M = 0.3;
// Width of the slope ramp (a normal's y) and the snow's wrap-diffuse width:
// engine::weather::k_snow_slope_ramp / k_snow_wrap.
public static const float SNOW_SLOPE_RAMP = 0.12;
public static const float SNOW_WRAP = 0.35;
// The share of a full 4x4 window of buried texels from which a point counts
// as fully buried (engine::weather::k_snow_burial_full).
public static const float SNOW_BURIAL_FULL = 0.8;
// Strength of the snow surface's low-frequency relief (slope scale).
public static const float SNOW_RELIEF = 1.0;
// A bed height meaning "no bed known": nothing is buried.
public static const float NO_SNOW_BED = 1.0e6;

// Still water's surface, after Lagarde, "Water drop 2b - Dynamic rain and
// its effects" (2013) and "Water drop 3b": a dielectric of IOR 1.33
// (f0 = ((1.33 - 1) / (1.33 + 1))^2 = 0.02) and the gloss of calm water. A
// puddle is a near-mirror, so what it shows is the scene around it: the
// screen-space reflections trace this lobe (weather_gbuffer.slang writes it
// into the GBuffer first), the environment fills where they miss.
public static const float WATER_F0 = 0.02;
static const float WATER_ROUGHNESS = 0.03; // calm water (rain rings it: rain_ripple_slope)

// Rain ripples on still water (R13.2), after Lagarde, "Water drop 2b -
// Dynamic rain and its effects" (2013): each drop landing on a puddle sends
// out a ring that widens and fades over its lifetime; drops land at random
// points of a lattice of cells, one per cell per cycle, with a random phase
// per cell. Evaluated procedurally (two offset lattices, each cell's ring
// may reach into its neighbours): returns the water surface's slope
// (dh/dx, dh/dz). `strength` is the share of cells struck per cycle.
public float2 rain_ripple_slope(float2 xz, float time, float strength) {
    float2 slope = float2(0.0, 0.0);
    [unroll]
    for (uint layer = 0; layer < 2; ++layer) {
        float cell = 0.42 + 0.21 * float(layer);
        float2 p = xz / cell + float2(0.37, 0.71) * float(layer);
        float2 base = floor(p);
        [unroll]
        for (int dz = -1; dz <= 1; ++dz) {
            [unroll]
            for (int dx = -1; dx <= 1; ++dx) {
                float2 c = base + float2(float(dx), float(dz));
                float t = time * (1.1 + 0.3 * float(layer)) + weather_hash(c + 13.1 * float(layer));
                float cycle = floor(t);
                float age = t - cycle;
                if (weather_hash(c + float2(cycle * 1.13, 9.1)) > strength) {
                    continue;
                }
                float2 centre = c + float2(weather_hash(c + float2(cycle * 0.37, 1.7)),
                                           weather_hash(c + float2(5.3, cycle * 0.61)));
                float2 d2 = p - centre;
                float d = length(d2);
                if (d < 1e-4) {
                    continue;
                }
                // A damped ring travelling outward: h = sin(x) exp(-x^2/8),
                // x = k (d - r); its slope along the radius.
                float x = (d - age * 0.9) * 24.0;
                float fade = (1.0 - age) * (1.0 - age);
                float dh = (cos(x) - 0.25 * x * sin(x)) * exp(-x * x * 0.125) * fade;
                slope += dh * (d2 / d) * 0.12;
            }
        }
    }
    return slope;
}

public struct WetLayer : ISurfaceLayer {
    public float wetness; // 0..1, soaking of porous surfaces
    public float water;   // 0..1, puddle water level on flat ground
    public float ripples; // 0..1, rain landing on the puddles (R13.2)
    public float time;    // ripple clock, seconds
    public GroundWater ground; // R14.1: the terrain's shape here (no_ground_water() off it)
    // R14.1: y of the geometric surface normal (the terrain's height-gradient
    // normal on terrain, the depth buffer's elsewhere) that decides whether
    // the ground is flat enough to hold water.
    public float flat_normal_y;

    public void apply(inout ShadingSurface s, float3 world_pos) {
        if (wetness <= 0.0) return;
        // Lagarde: rough dielectrics are porous; glossy surfaces and metals
        // are not.
        float porosity = saturate((s.roughness - 0.5) / 0.4) * (1.0 - s.metallic);
        float factor = lerp(1.0, 0.2, porosity);
        s.albedo *= lerp(1.0, factor, wetness);
        float gloss = 1.0 - s.roughness;
        gloss = lerp(1.0, gloss, lerp(1.0, factor, 0.5 * wetness));
        s.roughness = 1.0 - gloss;

        // Accumulated water: flat ground below the water level, collecting
        // where the ground's shape gathers it (lib/standing_water.slang).
        float a = standing_water(water, flat_normal_y, world_pos.xz, ground);
        if (a <= 0.0) return;
        s.water = a;
        s.roughness = lerp(s.roughness, WATER_ROUGHNESS, a);
        s.metallic = lerp(s.metallic, 0.0, a);
        s.dielectric_f0 = lerp(s.dielectric_f0, WATER_F0, a);
        float3 still = float3(0.0, 1.0, 0.0);
        if (ripples > 0.0 && a > 0.0) {
            float2 g = rain_ripple_slope(world_pos.xz, time, ripples);
            still = normalize(float3(-g.x, 1.0, -g.y));
        }
        s.normal = normalize(lerp(s.normal, still, a));
    }
}

// The share of rain reaching a surface point (R13.2): 1 in the open, 0
// under cover in the rain-occlusion map (Tatarchuk 2006). The point is
// offset along its normal (walls facing the rain are not their own cover)
// and filtered over 4x4 texels, which softens the edge of a dry patch.
// `origin`, `u`, `v`, `fall`: the map's frame (RainOcclusionFrame, packed as
// in lighting.slang's constants).
public float rain_exposure(Texture2D<float> map, float4 origin, float4 u, float4 v, float4 fall,
                           float3 world_pos, float3 normal) {
    float3 q = world_pos + normal * 0.15;
    float3 d = q - origin.xyz;
    float inv = 0.5 / origin.w;
    float3 m = float3(dot(d, u.xyz) * inv + 0.5, dot(d, v.xyz) * inv + 0.5, dot(d, fall.xyz) / u.w);
    if (any(m.xy < 0.0) || any(m.xy >= 1.0)) {
        return 1.0;
    }
    // A 3x3-texel tent filter, bilinearly weighted by the sub-texel position
    // (the shadow-map "bilinear PCF" of Castano, Shadow Mapping Summary, 2013;
    // GPU Gems ch. 11): the open fraction ramps smoothly across a cover edge
    // instead of stepping a third of the way at every texel boundary.
    int res = int(fall.w);
    float2 st = m.xy * float(res) - 0.5;
    int2 base = int2(floor(st));
    float2 f = st - float2(base);
    float wx[4] = { 1.0 - f.x, 1.0, 1.0, f.x };
    float wy[4] = { 1.0 - f.y, 1.0, 1.0, f.y };
    float open = 0.0;
    [unroll]
    for (int y = 0; y < 4; ++y) {
        [unroll]
        for (int x = 0; x < 4; ++x) {
            int2 t = clamp(base + int2(x - 1, y - 1), int2(0, 0), int2(res - 1, res - 1));
            float lit = m.z <= map.Load(int3(t, 0)) + v.w ? 1.0 : 0.0;
            open += lit * wx[x] * wy[y];
        }
    }
    // Toward the map's edge the cover fades out (outside it nothing is under
    // cover), so distant cover does not flip at a square boundary as the
    // camera moves.
    float2 r = abs(m.xy * 2.0 - 1.0);
    return lerp(open / 9.0, 1.0, smoothstep(0.9, 1.0, max(r.x, r.y)));
}

// How far a surface point sits above the bed a snowpack beside it would lie
// on (m, along the fall direction), from the rain-occlusion map: the lowest
// top surface within a texel of a point stepped 0.15 m out along the
// normal's horizontal part. A step's riser is its height above the ground in
// front of it; a flat top is its own bed (0); a point under a roof has its bed
// above it (negative). The lowest of the 2x2 texels, not their bilinear
// blend: beside a tall wall the blend would raise the bed onto the wall top.
// NO_SNOW_BED outside the map. Arguments as rain_exposure's.
public float snow_bed_height(Texture2D<float> map, float4 origin, float4 u, float4 v,
                             float4 fall, float3 world_pos, float3 normal) {
    float3 q = world_pos;
    float side = length(normal.xz);
    if (side > 1e-3) q.xz += normal.xz / side * 0.15;
    float3 d = q - origin.xyz;
    float inv = 0.5 / origin.w;
    float2 m = float2(dot(d, u.xyz) * inv + 0.5, dot(d, v.xyz) * inv + 0.5);
    if (any(m < 0.0) || any(m >= 1.0)) {
        return NO_SNOW_BED;
    }
    int res = int(fall.w);
    int2 base = int2(floor(m * float(res) - 0.5));
    float lowest = 0.0;
    [unroll]
    for (int y = 0; y < 2; ++y) {
        [unroll]
        for (int x = 0; x < 2; ++x) {
            int2 t = clamp(base + int2(x, y), int2(0, 0), int2(res - 1, res - 1));
            lowest = max(lowest, map.Load(int3(t, 0)));
        }
    }
    return lowest * u.w - dot(world_pos - origin.xyz, fall.xyz);
}

// How buried one occlusion-map texel says a point is (engine::weather::
// snow_burial): 1 within the snowpack's depth `depth` of its bed, 0 under a
// roof (the bed above the point) and on tall tops.
float snow_burial_of(float bed_height, float depth) {
    return (1.0 - smoothstep(0.6 * depth, depth, bed_height)) *
           smoothstep(-0.14, -0.05, bed_height);
}

// The burial filtered over the map's texels (#311): each of the 4x4 texels
// around the point is judged on its own and the results are blended with the
// bilinear tent of rain_exposure (Castano 2013), so a bare patch's edge ramps
// over about three texels instead of stepping at every texel boundary. The
// bed *height* (snow_bed_height) keeps the lowest-of-2x2 rule; only the
// verdict is filtered, so a tall wall's top still does not raise the bed.
// engine::weather::snow_burial_filtered is the CPU reference. 0 outside the map.
public float snow_bed_burial(Texture2D<float> map, float4 origin, float4 u, float4 v, float4 fall,
                             float3 world_pos, float3 normal, float depth) {
    float3 q = world_pos;
    float side = length(normal.xz);
    if (side > 1e-3) q.xz += normal.xz / side * 0.15;
    float3 d = q - origin.xyz;
    float inv = 0.5 / origin.w;
    float2 m = float2(dot(d, u.xyz) * inv + 0.5, dot(d, v.xyz) * inv + 0.5);
    if (any(m < 0.0) || any(m >= 1.0)) {
        return 0.0;
    }
    int res = int(fall.w);
    float2 st = m * float(res) - 0.5;
    int2 base = int2(floor(st));
    float2 f = st - float2(base);
    float wx[4] = { 1.0 - f.x, 1.0, 1.0, f.x };
    float wy[4] = { 1.0 - f.y, 1.0, 1.0, f.y };
    float along = dot(world_pos - origin.xyz, fall.xyz);
    float sum = 0.0;
    [unroll]
    for (int y = 0; y < 4; ++y) {
        [unroll]
        for (int x = 0; x < 4; ++x) {
            int2 t = clamp(base + int2(x - 1, y - 1), int2(0, 0), int2(res - 1, res - 1));
            float bed = map.Load(int3(t, 0)) * u.w - along;
            sum += snow_burial_of(bed, depth) * wx[x] * wy[y];
        }
    }
    // The tent's average is below 1 wherever any texel of the window is not
    // buried (a kerb's foot, a step's edge), which let the covered material
    // show through as a thin dark line: the verdict saturates at
    // SNOW_BURIAL_FULL of a full window instead.
    return saturate(sum / (9.0 * SNOW_BURIAL_FULL));
}

// Energy-normalised wrap diffuse, (n.l + w) / (1 + w)^2 on n.l >= -w (McAuley,
// "Energy-Conserving Wrapped Diffuse", 2011; wrap lighting: Green, GPU Gems ch. 16)
// (engine::weather::wrap_diffuse); its integral over the sphere is Lambert's.
public float wrap_diffuse(float n_dot_l, float wrap) {
    return saturate((n_dot_l + wrap) / (1.0 + wrap)) / (1.0 + wrap);
}

float snow_ramp(float x) {
    float t = saturate(x);
    return t * t * (3.0 - 2.0 * t); // the edge's thickness profile
}

// Low-frequency relief of the snow surface: the gradient (dh/dx, dh/dz) of
// two octaves of value noise, ~0.6 m and ~1.5 m across.
float2 snow_relief_slope(float2 xz) {
    const float e = 0.05;
    float2 g = float2(0.0, 0.0);
    [unroll]
    for (int o = 0; o < 2; ++o) {
        float f = o == 0 ? 1.7 : 0.7;
        float a = o == 0 ? 0.35 : 0.65;
        float2 p = xz * f;
        float h0 = weather_noise(p);
        g += a * float2(weather_noise(p + float2(e, 0.0)) - h0, weather_noise(p + float2(0.0, e)) - h0) * (f / e) * 0.1;
    }
    return g;
}

// Snow sparkle: sunlight glinting off ice facets. A lattice of 2 cm cells in
// world space, each holding one facet whose normal is a hashed tilt of the
// surface normal; a cell glints when its facet mirrors the sun toward the
// eye. World-space cells keep the glints still in space (they twinkle only as
// the view moves, and are stable under TAA); they fade out where a cell is
// smaller than a pixel (`pixel_m`), so distance does not alias. After the
// idea of Jakob et al., "Discrete Stochastic Microfacet Models" (2014) and
// Zirr & Kaplanyan, "Real-time Rendering of Procedural Multiscale
// Materials" (I3D 2016); the hash is pcg3d (Jarzynski & Olano 2020).
// Returns the radiance factor to multiply the sun's by.
// engine::weather::snow_sparkle is the CPU reference.
public float snow_sparkle(float3 world_pos, float3 n, float3 v, float3 l, float pixel_m) {
    const float cell = 0.02;
    float fade = saturate((cell / max(pixel_m, 1e-5) - 1.0) * 0.5);
    if (fade <= 0.0) return 0.0;
    int3 c = int3(floor(world_pos / cell));
    float3 r = unit_floats(pcg3d(uint3(c))) * 2.0 - 1.0;
    float3 facet = normalize(n + r * 0.9);
    float3 h = normalize(l + v);
    float glint = smoothstep(0.994, 1.0, dot(facet, h));
    return glint * saturate(dot(n, l)) * 0.5 * fade;
}

public struct SnowLayer : ISurfaceLayer {
    public float amount;     // 0..1 accumulated snow
    public float snowline;   // the terrain's snowline (m); very high without terrain
    public float bed_height; // m above the snow bed beside the point (snow_bed_height)
    public float burial;     // 0..1 filtered burial under the snowpack (snow_bed_burial)
    // 0..1 share of the snowfall reaching the point (rain_exposure's filtered
    // cover): scales the coverage, so the edge of a bare patch ramps over the
    // filter's width instead of snapping on once a third of the snow arrives.
    public float open;
    // The geometric (depth-buffer) normal, where it agrees with the GBuffer's
    // (else the GBuffer's): snow fills the normal map's small relief toward it.
    public float3 geometric_normal;

    public void apply(inout ShadingSurface s, float3 world_pos) {
        if (amount <= 0.0) return;
        float n = weather_noise(world_pos.xz * 0.9) * 0.7 + weather_noise(world_pos.xz * 3.7) * 0.3;
        // Deeper above the (descending) snowline.
        float line = snowline - amount * SNOWLINE_DROP_M;
        float high = smoothstep(line - 40.0, line + 40.0, world_pos.y + (n - 0.5) * 30.0);
        float cover = saturate(amount + high * saturate(amount * 4.0) * 0.6);
        // Facing up: steeper faces hold snow as the cover deepens.
        float threshold = 1.0 - 0.8 * cover;
        float noise = (n - 0.5) * 0.8;
        float settle = saturate(cover * 3.0);
        float mask = snow_ramp((s.normal.y - threshold) / SNOW_SLOPE_RAMP + noise) * settle;
        // Buried below the snowpack's surface: the point shows that surface,
        // which lies flat on the bed and has the cover of flat ground here,
        // so a buried riser matches the ground in front of it.
        float depth = amount * SNOW_DEPTH_M;
        float surface = snow_ramp((1.0 - threshold) / SNOW_SLOPE_RAMP + noise) * settle;
        float buried = burial * surface * open;
        mask = max(mask * open, buried);
        if (mask <= 0.0) return;
        s.albedo = lerp(s.albedo, SNOW_ALBEDO, mask);
        s.roughness = lerp(s.roughness, SNOW_ROUGHNESS, mask);
        s.metallic = lerp(s.metallic, 0.0, mask);
        s.dielectric_f0 = lerp(s.dielectric_f0, 0.04, mask);
        s.transmission *= 1.0 - mask;
        s.water *= 1.0 - mask; // snow lies over the puddle
        s.snow = max(s.snow, mask);
        s.hidden = max(s.hidden, buried);
        if (buried > 0.0) s.hidden_lift = max(s.hidden_lift, depth - max(bed_height, 0.0));
        // The snow surface keeps the geometry's own normal, so lit and
        // shadowed faces differ (flattening toward +y made every face
        // shade alike), plus a low-frequency relief. Snow fills the normal
        // map's small relief; where it buries the face, the snow surface
        // (lying flat on the bed) replaces it.
        float2 slope = snow_relief_slope(world_pos.xz);
        float3 base = normalize(lerp(geometric_normal, float3(0.0, 1.0, 0.0), buried));
        float3 snow_n = normalize(base + float3(-slope.x, 0.0, -slope.y) * SNOW_RELIEF);
        s.normal = normalize(lerp(s.normal, snow_n, max(0.6 * mask, buried)));
    }
}
