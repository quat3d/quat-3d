// standing_water.slang — where rain water stands on the ground (R14.1;
// issues #202 and #255). One module answers "how deep is the puddle here" for
// every consumer, so they agree texel for texel:
//
//   weather_gbuffer.slang (WetLayer, lib/weather_surface.slang) turns the
//   GBuffer's ground into still water where the depth is positive, before
//   GTAO, the screen-space reflections and the lighting read it;
//   grass_generate.slang thins the blades there (and on the muddy margin just
//   outside), so wet hollows read as puddles and mud, not as a lawn growing
//   through the water.
//
// The puddle height field is in [0, 1]: lower values fill first, and the
// weather's water level (WeatherSurfaces::puddle_level, 0 .. 0.45) floods
// everything below it: Lagarde's accumulated water, "Water drop 3b -
// Physically based wet surfaces" (2013), where a height map below the flood
// level becomes a puddle. On terrain that height comes from where water
// would collect: in hollows (the terrain attributes' concavity, R26.1) and
// along drainage lines (their flow accumulation, multiple-flow-direction
// after Freeman, "Calculating catchment area with divergent flow based on a
// regular grid", 1991). Low-amplitude metre-scale noise only breaks up the
// shoreline. Off the terrain (placed meshes: a porch path) no shape is known
// and the R13.1 value-noise field stands: puddles grouped in ~10 m patches.
//
// engine::renderer::standing_water (include/engine/renderer/standing_water.hpp)
// is the CPU mirror the tests compare against; keep the two in step.

// Sin-free hash12 + value noise (as terrain.slang / atmosphere.slang).
public float weather_hash(float2 p) {
    float3 q = frac(float3(p.x, p.y, p.x) * 0.1031);
    q += dot(q, float3(q.y, q.z, q.x) + 33.33);
    return frac((q.x + q.y) * q.z);
}

public float weather_noise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(weather_hash(i), weather_hash(i + float2(1, 0)), u.x),
                lerp(weather_hash(i + float2(0, 1)), weather_hash(i + float2(1, 1)), u.x), u.y);
}

// What the ground says about water at a point: the terrain attributes'
// concavity (-1 crest .. 1 hollow) and flow wetness (0 dry .. 1 water
// collects), and how far the point lies on that terrain (0 = a mesh above or
// beside it, or no terrain: the attributes do not describe it).
public struct GroundWater {
    public float concavity;
    public float flow;
    public float terrain;
}

public GroundWater no_ground_water() {
    GroundWater g;
    g.concavity = 0.0;
    g.flow = 0.0;
    g.terrain = 0.0;
    return g;
}

// From a texel of the terrain attribute image (TerrainAttributeBaker: r =
// concavity * 0.5 + 0.5, g = flow wetness).
public GroundWater ground_water_from_attributes(float4 attributes, float terrain) {
    GroundWater g;
    g.concavity = attributes.r * 2.0 - 1.0;
    g.flow = attributes.g;
    g.terrain = saturate(terrain);
    return g;
}

// Water depth (in puddle-height units) over which the shore turns into open
// water.
public static const float PUDDLE_SHORE = 0.06;
// Grass gives way this far (puddle-height units) before the shoreline: the
// muddy margin around standing water.
public static const float PUDDLE_MUD = 0.05;

// The R13.1 field: metre-scale puddles grouped in ~10 m patches, the
// contrast stretched so a water level of 0.5 floods about half the ground.
public float puddle_noise_height(float2 xz) {
    float macro = weather_noise(xz * 0.09 + float2(31.7, 11.3));
    float local = weather_noise(xz * 0.45) * 0.6 + weather_noise(xz * 1.3 + 7.1) * 0.4;
    return saturate(0.5 + (local * 0.65 + macro * 0.35 - 0.5) * 2.0);
}

// The terrain field: how readily water collects here, minus a shoreline
// noise of +-0.15. Concavity is curvature, not depth (a bowl's sides are as
// concave as its floor), so the catchment above the point (flow) adds to it:
// a hollow fills from its lowest point outward as the water level rises, and
// a drainage line alone fills once it gathers a large catchment.
public float terrain_puddle_height(float2 xz, GroundWater g) {
    float basin = smoothstep(0.02, 0.4, g.concavity);
    float channel = smoothstep(0.35, 0.85, g.flow);
    float collect = saturate(basin + 0.85 * channel);
    float shore = weather_noise(xz * 0.45) * 0.6 + weather_noise(xz * 1.3 + 7.1) * 0.4;
    return saturate(1.0 - collect + (shore - 0.5) * 0.3);
}

public float puddle_height(float2 xz, GroundWater g) {
    if (g.terrain <= 0.0) return puddle_noise_height(xz);
    if (g.terrain >= 1.0) return terrain_puddle_height(xz, g);
    return lerp(puddle_noise_height(xz), terrain_puddle_height(xz, g), g.terrain);
}

// Water stands on (nearly) flat ground only. `normal_y` is the geometric
// surface's (on terrain the tile's height-gradient normal, terrain_tile_normal),
// never a normal-mapped shading normal: every consumer judges the same ground.
public float puddle_flatness(float normal_y) { return smoothstep(0.94, 0.985, normal_y); }

// Depth of the water above the puddle field at water level `level` (> 0:
// submerged), in puddle-height units.
public float puddle_depth(float level, float2 xz, GroundWater g) {
    return level - puddle_height(xz, g);
}

// 0 = dry ground .. 1 = open still water (the shore ramps over PUDDLE_SHORE).
public float standing_water(float level, float normal_y, float2 xz, GroundWater g) {
    if (level <= 0.0) return 0.0;
    float flat = puddle_flatness(normal_y);
    if (flat <= 0.0) return 0.0;
    return flat * smoothstep(0.0, PUDDLE_SHORE, puddle_depth(level, xz, g));
}

// The share of grass that grows here (1 dry): blades give way from the muddy
// margin PUDDLE_MUD outside the shore and are gone once the shore turns
// into open water.
public float grass_water_keep(float level, float normal_y, float2 xz, GroundWater g) {
    if (level <= 0.0) return 1.0;
    float flat = puddle_flatness(normal_y);
    if (flat <= 0.0) return 1.0;
    return 1.0 - flat * smoothstep(-PUDDLE_MUD, PUDDLE_SHORE * 0.5, puddle_depth(level, xz, g));
}

// Terrain tiles as the grass and lighting passes receive them
// (engine::renderer::TerrainHeightTile): `rect` = origin XZ, size, base y;
// `du` = 1 / resolution. The uv of `xz` (texel i at i * size / (res - 1),
// as Heightmap::sample, physics and the CDLOD terrain place them), or false
// outside the tile.
public bool terrain_tile_uv(float4 rect, float du, float2 xz, out float2 uv) {
    const float2 local = xz - rect.xy;
    uv = local / rect.z * (1.0 - du) + 0.5 * du;
    return all(local >= 0.0) && all(local <= rect.z);
}

public float4 sample_tile4(Texture2D t0, Texture2D t1, Texture2D t2, Texture2D t3,
                           SamplerState s, uint tile, float2 uv) {
    switch (tile) {
    case 0: return t0.SampleLevel(s, uv, 0.0);
    case 1: return t1.SampleLevel(s, uv, 0.0);
    case 2: return t2.SampleLevel(s, uv, 0.0);
    default: return t3.SampleLevel(s, uv, 0.0);
    }
}

// The terrain's geometric normal at `uv` of tile `tile`: central differences
// one texel (`du` = 1 / resolution, `mpt` metres per texel) to each side.
// The grass (grass_common.slang) and the weather GBuffer pass judge a
// puddle's flatness by it, so both see the same ground (R14.1).
public float3 terrain_tile_normal(Texture2D h0, Texture2D h1, Texture2D h2, Texture2D h3,
                                  SamplerState s, uint tile, float2 uv, float du, float mpt) {
    const float hl = sample_tile4(h0, h1, h2, h3, s, tile, uv - float2(du, 0.0)).r;
    const float hr = sample_tile4(h0, h1, h2, h3, s, tile, uv + float2(du, 0.0)).r;
    const float hd = sample_tile4(h0, h1, h2, h3, s, tile, uv - float2(0.0, du)).r;
    const float hu = sample_tile4(h0, h1, h2, h3, s, tile, uv + float2(0.0, du)).r;
    return normalize(float3(hl - hr, 2.0 * mpt, hd - hu));
}

// How far the texel quad around `uv` is from a plane: |h00 + h11 - h01 - h10|
// (m). The rendered terrain splits the quad into two triangles while the
// height is sampled bilinearly; the two differ by up to a quarter of this.
public float terrain_tile_twist(Texture2D h0, Texture2D h1, Texture2D h2, Texture2D h3,
                                SamplerState s, uint tile, float2 uv, float du) {
    const float2 base = (floor(uv / du - 0.5) + 0.5) * du; // texel centre below-left
    const float h00 = sample_tile4(h0, h1, h2, h3, s, tile, base).r;
    const float h10 = sample_tile4(h0, h1, h2, h3, s, tile, base + float2(du, 0.0)).r;
    const float h01 = sample_tile4(h0, h1, h2, h3, s, tile, base + float2(0.0, du)).r;
    const float h11 = sample_tile4(h0, h1, h2, h3, s, tile, base + float2(du, du)).r;
    return abs(h00 + h11 - h01 - h10);
}
