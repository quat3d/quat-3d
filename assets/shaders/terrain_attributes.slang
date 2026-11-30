// terrain_attributes.slang — per-tile surface attributes for the terrain
// material (ROADMAP R26.1), baked once when a tile is adopted.
//
//   attr_gather    g_pad = the tile and its apron (see Tile borders below)
//   attr_weights   g_wsum[i]  = total outflow weight of texel i (MFD)
//   attr_flow_init g_flow[0..n) = 1 (each texel's own rain)
//   attr_flow_step g_flow[next] = 1 + sum over the 8 neighbours j of
//                  g_flow[cur][j] x (share of j's outflow that reaches i)
//   attr_finalize  g_out.r = concavity * 0.5 + 0.5, g_out.g = flow wetness
//
// Flow is multiple-flow-direction accumulation (Freeman, "Calculating
// catchment area with divergent flow based on a regular grid", Computers &
// Geosciences 17(3), 1991; contour-length weights after Quinn et al. 1991):
// each texel passes its accumulated water to every lower neighbour in
// proportion to (tan slope)^1.1 x contour length. The steps are Jacobi
// sweeps, so N sweeps gather the catchment within N texels: enough for the
// gullies and hollows the material reads (the GPU erosion carves them at
// this scale), and the result is a deterministic function of the heights.
// Concavity is the mean height of rings at 2 and 6 texels minus the centre
// height, over the ring radius (positive in hollows, negative on crests).
// engine::renderer::terrain_attributes_reference is the CPU mirror the GPU
// test compares against.
//
// Tile borders: a tile is baked over a padded domain, the tile plus an apron
// of `apron` texels gathered from its loaded neighbours (attr_gather; tiles
// share their edge texel). Flow at a texel after N Jacobi sweeps depends only
// on the heights within N + 1 texels, so with apron >= sweeps + 2 both tiles
// compute their shared edge from the same heights and agree exactly. A
// neighbour that is not loaded is outside the domain (no rain, no flow, and
// heights clamped to the loaded area for the concavity rings): with none
// loaded the bake is exactly the single-tile reference, and with a
// rectangle of tiles loaded it is the bake of the joined field. The terrain pass re-bakes a
// tile's neighbours when it arrives.

struct Push {
    uint  resolution;   // tile texels per side
    float metres;       // per texel
    uint  cur;          // flow half holding the current sweep (0 or 1)
    uint  apron;        // texels gathered around the tile on each side
    uint  present;      // bit (ry * 3 + rx): neighbour region loaded (bit 4 = the tile)
    uint  pad0;
    uint  pad1;
    uint  pad2;
}
[[vk::push_constant]] Push pc;

// The 3 x 3 neighbourhood, row-major from (-1, -1); g_n4 is the tile itself.
// Unloaded neighbours are bound to the tile's view and masked out by `present`.
Texture2D<float>            g_n0;
Texture2D<float>            g_n1;
Texture2D<float>            g_n2;
Texture2D<float>            g_n3;
Texture2D<float>            g_n4;
Texture2D<float>            g_n5;
Texture2D<float>            g_n6;
Texture2D<float>            g_n7;
Texture2D<float>            g_n8;
RWStructuredBuffer<float>   g_pad;   // padded heights, side x side
RWStructuredBuffer<float>   g_flow;  // 2 x side²: accumulated flow, ping-pong halves
RWStructuredBuffer<float>   g_wsum;  // side²: total outflow weight per texel
[[vk::image_format("rgba8")]]
RWTexture2D<float4>         g_out;   // the tile only

static const int2 k_offsets[8] = {int2(-1, -1), int2(0, -1), int2(1, -1), int2(-1, 0),
                                  int2(1, 0),   int2(-1, 1), int2(0, 1),  int2(1, 1)};

int side() { return int(pc.resolution + 2u * pc.apron); }

// Neighbour region (0..2 per axis) of padded texel p.
int2 region_of(int2 p) {
    const int a = int(pc.apron);
    const int r = int(pc.resolution);
    return int2(p.x < a ? 0 : (p.x < a + r ? 1 : 2), p.y < a ? 0 : (p.y < a + r ? 1 : 2));
}

// In the padded domain and in a loaded region.
bool inside(int2 p) {
    if (any(p < int2(0, 0)) || any(p >= int2(side(), side()))) return false;
    const int2 g = region_of(p);
    return ((pc.present >> uint(g.y * 3 + g.x)) & 1u) != 0u;
}

uint index_of(int2 p) { return uint(p.y) * uint(side()) + uint(p.x); }

bool loaded(uint region) { return ((pc.present >> region) & 1u) != 0u; }

// Heights outside the loaded regions clamp to the loaded area: first to the
// box the loaded edge neighbours span (what a bake of the joined tiles
// clamps to), then, for a notch (a missing corner), to the tile itself. With
// no neighbours this is the single-tile rule.
float height_at(int2 p) {
    if (!inside(p)) {
        const int a = int(pc.apron);
        const int r = int(pc.resolution);
        const int2 lo = int2(loaded(3u) ? 0 : a, loaded(1u) ? 0 : a);
        const int2 hi = int2(loaded(5u) ? side() - 1 : a + r - 1, loaded(7u) ? side() - 1 : a + r - 1);
        p = clamp(p, lo, hi);
        if (!inside(p)) p = clamp(p, int2(a, a), int2(a + r - 1, a + r - 1));
    }
    return g_pad[index_of(p)];
}

// Weight of the flow from texel `from` (height hf) to its neighbour at offset
// `o` (height ht): (tan slope)^1.1 x contour length (0.5 cardinal, 0.354
// diagonal).
float outflow_weight(float hf, float ht, int2 o) {
    const bool diagonal = o.x != 0 && o.y != 0;
    const float dist = pc.metres * (diagonal ? 1.41421356 : 1.0);
    const float drop = hf - ht;
    if (drop <= 0.0) return 0.0;
    return pow(drop / dist, 1.1) * (diagonal ? 0.35355339 : 0.5);
}

float load_region(int k, int2 t) {
    const int3 c = int3(t, 0);
    switch (k) {
    case 0: return g_n0.Load(c);
    case 1: return g_n1.Load(c);
    case 2: return g_n2.Load(c);
    case 3: return g_n3.Load(c);
    case 5: return g_n5.Load(c);
    case 6: return g_n6.Load(c);
    case 7: return g_n7.Load(c);
    case 8: return g_n8.Load(c);
    default: return g_n4.Load(c);
    }
}

// g_pad = the neighbourhood's heights (tiles share their edge texel, so a
// neighbour one tile east starts resolution - 1 texels east).
[shader("compute")]
[numthreads(8, 8, 1)]
void attr_gather(uint3 id : SV_DispatchThreadID) {
    const int2 p = int2(id.xy);
    if (any(p >= int2(side(), side()))) return;
    if (!inside(p)) {
        g_pad[index_of(p)] = 0.0;
        return;
    }
    const int2 g = region_of(p);
    const int last = int(pc.resolution) - 1;
    const int2 local = p - int2(int(pc.apron), int(pc.apron)); // tile texel, may lie outside
    const int2 t = local - (g - int2(1, 1)) * last;
    g_pad[index_of(p)] = load_region(g.y * 3 + g.x, t);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void attr_weights(uint3 id : SV_DispatchThreadID) {
    const int2 p = int2(id.xy);
    if (!inside(p)) return;
    const float h = height_at(p);
    float sum = 0.0;
    for (int k = 0; k < 8; ++k) {
        const int2 q = p + k_offsets[k];
        if (inside(q)) sum += outflow_weight(h, height_at(q), k_offsets[k]);
    }
    g_wsum[index_of(p)] = sum;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void attr_flow_init(uint3 id : SV_DispatchThreadID) {
    const int2 p = int2(id.xy);
    if (!inside(p)) return;
    g_flow[index_of(p)] = 1.0;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void attr_flow_step(uint3 id : SV_DispatchThreadID) {
    const int2 p = int2(id.xy);
    if (!inside(p)) return;
    const uint n = uint(side() * side());
    const uint src = pc.cur * n;
    const uint dst = (1u - pc.cur) * n;
    const float h = height_at(p);
    float acc = 1.0;
    for (int k = 0; k < 8; ++k) {
        const int2 q = p + k_offsets[k];
        if (!inside(q)) continue;
        const uint qi = index_of(q);
        const float total = g_wsum[qi];
        if (total <= 0.0) continue;
        const float w = outflow_weight(height_at(q), h, -k_offsets[k]);
        acc += g_flow[src + qi] * (w / total);
    }
    g_flow[dst + index_of(p)] = acc;
}

float ring_mean(int2 p, int r) {
    return 0.125 * (height_at(p + int2(r, 0)) + height_at(p - int2(r, 0)) +
                    height_at(p + int2(0, r)) + height_at(p - int2(0, r)) +
                    height_at(p + int2(r, r)) + height_at(p - int2(r, r)) +
                    height_at(p + int2(r, -r)) + height_at(p - int2(r, -r)));
}

// The tile's texels only (dispatched over resolution²).
[shader("compute")]
[numthreads(8, 8, 1)]
void attr_finalize(uint3 id : SV_DispatchThreadID) {
    const int2 t = int2(id.xy);
    if (any(t >= int2(int(pc.resolution), int(pc.resolution)))) return;
    const int2 p = t + int2(int(pc.apron), int(pc.apron));
    const float h = height_at(p);
    const float c2 = (ring_mean(p, 2) - h) / (2.0 * pc.metres);
    const float c6 = (ring_mean(p, 6) - h) / (6.0 * pc.metres);
    const float concavity = clamp(2.5 * (c2 + c6), -1.0, 1.0);
    const float flow = g_flow[pc.cur * uint(side() * side()) + index_of(p)];
    const float wet = saturate(log2(max(flow, 1.0)) / 10.0);
    g_out[t] = float4(concavity * 0.5 + 0.5, wet, 0.0, 1.0);
}
