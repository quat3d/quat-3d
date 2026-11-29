// terrain_edit.slang — terrain edit stamps on the GPU (ROADMAP G19.1).
//
// Applies an ordered stamp list (engine/terrain/edits.hpp) to one tile's
// height field and paint, inside an R10.2 synthesis job (TerrainEditPass):
//
//   edit_init       g_base = g_heights (kept for later CPU recomputes),
//                   g_paint = no material, full grass
//   edit_pointwise  stamps [first, first + count), none of them smooth, in
//                   order per texel: flatten / raise / lower / paint
//   edit_copy       g_scratch = g_heights (one smooth pass's input)
//   edit_smooth     stamp `first`: 3x3 binomial blur of g_scratch blended by
//                   coverage x strength (tile-border texels excluded)
//
// The arithmetic mirrors src/terrain/edits.cpp and edits_apply.cpp operation
// for operation; per-edge reciprocals and plane slopes arrive precomputed
// (PackedStamps), so neither side divides where the other multiplies; with
// no contraction and correctly rounded square roots (below) the result is
// the CPU reference's, bit for bit (tests/render/terrain_edit_gpu_test.cpp).
// Distances are Quilez's 2D signed distance functions (circle, segment,
// sdPolygon).

// Mirrors terrain::PackedStamp (96 bytes, std430).
struct Stamp {
    uint   op;     // StampOp: flatten 0, raise 1, lower 2, smooth 3, paint 4
    uint   shape;  // StampShape: circle 0, capsule 1, polygon 2
    uint   first;  // first point / edge
    uint   count;
    float  radius;
    float  falloff;
    float  inv_falloff;
    float  strength;
    float  amount; // signed
    float  height;
    float2 pivot;
    float2 slope;
    uint   channel;
    float  value;
    uint   iterations;
    uint   pad0;
    uint   pad1;
    uint   pad2;
    float4 bounds; // min xz, max xz
};

struct Push {
    int   tile_x;    // world tile coordinate
    int   tile_z;
    uint  res;       // texels per side
    float texel_m;   // tile_size / (res - 1)
    float half_size; // tile_size / 2
    uint  first;     // first stamp (edit_pointwise), the stamp (edit_smooth)
    uint  count;     // stamps (edit_pointwise)
};
[[vk::push_constant]] Push pc;

StructuredBuffer<Stamp>   g_stamps;
StructuredBuffer<float2>  g_points;
StructuredBuffer<float4>  g_edges;   // xy = edge vector, z = 1 / dot(edge, edge)
RWStructuredBuffer<float> g_heights; // the tile, metres
RWStructuredBuffer<float> g_base;    // the generated heights
RWStructuredBuffer<float> g_scratch; // smooth input
RWStructuredBuffer<uint>  g_paint;   // RGBA8: dirt, gravel, soil, grass mask

static const uint OP_FLATTEN = 0;
static const uint OP_SMOOTH = 3;
static const uint OP_PAINT = 4;
static const uint SHAPE_CIRCLE = 0;
static const uint SHAPE_CAPSULE = 1;
static const uint PAINT_DEFAULT = 0xFF000000u;
// float(1 / 255), spelled out so no compiler folds it differently.
static const float INV_255 = asfloat(0x3B808081u);

bool inside(uint3 id) { return id.x < pc.res && id.y < pc.res; }
uint index_of(uint x, uint z) { return z * pc.res + x; }

// Strict float: TerrainEditPass loads this module through
// PipelineCache::load(..., {.strict_float = true}), which decorates every
// float arithmetic result NoContraction (slangc 2025.6.1 drops `precise` on
// its direct SPIR-V path; the `precise` qualifiers below state the intent and
// take effect wherever Slang honours them). Vulkan then rounds every float
// +, -, * correctly, which with the corrected square root below makes these
// kernels match the CPU reference bit for bit (edits.cpp is compiled with
// -ffp-contract=off / MSVC /fp:precise for the same reason).

// TileFrame::texel_position: the world texel lattice index times the texel.
float2 texel_position(uint x, uint z) {
    const int span = int(pc.res) - 1;
    const int gx = pc.tile_x * span + int(x);
    const int gz = pc.tile_z * span + int(z);
    precise float px = float(gx) * pc.texel_m;
    precise float pz = float(gz) * pc.texel_m;
    precise float rx = px - pc.half_size;
    precise float rz = pz - pc.half_size;
    return float2(rx, rz);
}

float lerp_ref(float x, float y, float a) {
    precise float keep = 1.0 - a;
    precise float l = x * keep;
    precise float r = y * a;
    precise float sum = l + r;
    return sum;
}

float dot2(float2 a, float2 b) {
    precise float x = a.x * b.x;
    precise float y = a.y * b.y;
    precise float sum = x + y;
    return sum;
}

float2 sub2(float2 a, float2 b) {
    precise float x = a.x - b.x;
    precise float y = a.y - b.y;
    return float2(x, y);
}

// a - e * h, componentwise.
float2 sub_scaled(float2 a, float2 e, float h) {
    precise float ex = e.x * h;
    precise float ey = e.y * h;
    precise float x = a.x - ex;
    precise float y = a.y - ey;
    return float2(x, y);
}

// --- engine/terrain/edit_math.hpp, op for op --------------------------------
// The driver's sqrt is only accurate to a few ulps; the midpoint tests below
// (Dekker products, TwoSum, an exact expansion sign) correct it to the
// IEEE-754 round-to-nearest result the CPU's std::sqrt returns.

float2 two_sum(float a, float b) {
    precise float s = a + b;
    precise float bb = s - a;
    precise float sb = s - bb;
    precise float ea = a - sb;
    precise float eb = b - bb;
    precise float err = ea + eb;
    return float2(s, err);
}

float2 two_square(float a) {
    precise float c = 4097.0 * a;
    precise float cm = c - a;
    precise float ahi = c - cm;
    precise float alo = a - ahi;
    precise float p = a * a;
    precise float hh = ahi * ahi;
    precise float t0 = hh - p;
    precise float two_ahi = 2.0 * ahi;
    precise float hl = two_ahi * alo;
    precise float t1 = t0 + hl;
    precise float ll = alo * alo;
    precise float q = t1 + ll;
    return float2(p, q);
}

int exact_sign5(float t0, float t1, float t2, float t3, float t4) {
    float terms[5] = { t0, t1, t2, t3, t4 };
    float e[5] = { 0.0, 0.0, 0.0, 0.0, 0.0 };
    int m = 0;
    for (int k = 0; k < 5; ++k) {
        float q = terms[k];
        for (int i = 0; i < m; ++i) {
            const float2 s = two_sum(q, e[i]);
            e[i] = s.y;
            q = s.x;
        }
        e[m] = q;
        m = m + 1;
    }
    for (int i = m - 1; i >= 0; --i) {
        if (e[i] > 0.0) return 1;
        if (e[i] < 0.0) return -1;
    }
    return 0;
}

int midpoint_side(float x, float s, float h) {
    const float2 sq = two_square(s);
    precise float two_s = 2.0 * s;
    precise float sh = two_s * h;
    precise float hh = h * h;
    return exact_sign5(x, -sq.x, -sq.y, -sh, -hh);
}

float exact_sqrt(float x) {
    if (!(x > 0.0)) return 0.0;
    float s = sqrt(x); // an estimate, corrected below
    for (int step = 0; step < 8; ++step) {
        const uint bits = asuint(s);
        const float up = asfloat(bits + 1u);
        const float down = asfloat(bits - 1u);
        precise float du = up - s;
        precise float hu = 0.5 * du;
        precise float dd = s - down;
        precise float hd = -0.5 * dd;
        if (midpoint_side(x, s, hu) > 0) {
            s = up;
        } else if (midpoint_side(x, s, hd) < 0) {
            s = down;
        } else {
            break;
        }
    }
    return s;
}

bool in_bounds(Stamp s, float2 p) {
    return !(p.x < s.bounds.x || p.y < s.bounds.y || p.x > s.bounds.z || p.y > s.bounds.w);
}

// terrain::packed_coverage.
float coverage(Stamp s, float2 p) {
    float d = 0.0;
    const float2 w0 = sub2(p, g_points[s.first]);
    if (s.shape == SHAPE_CIRCLE) {
        d = exact_sqrt(dot2(w0, w0));
    } else if (s.shape == SHAPE_CAPSULE) {
        float best = dot2(w0, w0);
        for (uint i = 0; i + 1 < s.count; ++i) {
            const float4 e4 = g_edges[s.first + i];
            const float2 e = e4.xy;
            const float2 w = sub2(p, g_points[s.first + i]);
            precise float proj = dot2(w, e) * e4.z;
            const float h = clamp(proj, 0.0, 1.0);
            const float2 b = sub_scaled(w, e, h);
            best = min(best, dot2(b, b));
        }
        d = exact_sqrt(best);
    } else {
        float best = dot2(w0, w0);
        float sgn = 1.0;
        for (uint i = 0; i < s.count; ++i) {
            const float4 e4 = g_edges[s.first + i];
            const float2 e = e4.xy; // v[i - 1] - v[i]
            const float2 v = g_points[s.first + i];
            const float2 w = sub2(p, v);
            precise float proj = dot2(w, e) * e4.z;
            const float h = clamp(proj, 0.0, 1.0);
            const float2 b = sub_scaled(w, e, h);
            best = min(best, dot2(b, b));
            precise float prev_y = v.y + e.y;
            precise float cross_l = e.x * w.y;
            precise float cross_r = e.y * w.x;
            const bool c0 = p.y >= v.y;
            const bool c1 = p.y < prev_y;
            const bool c2 = cross_l > cross_r;
            if ((c0 && c1 && c2) || (!c0 && !c1 && !c2)) sgn = -sgn;
        }
        precise float root = exact_sqrt(best);
        d = sgn * root;
    }
    precise float dr = d - s.radius;
    if (dr <= 0.0) return 1.0;
    if (s.inv_falloff == 0.0) return 0.0;
    precise float scaled = dr * s.inv_falloff;
    const float t = min(scaled, 1.0);
    precise float tt = t * t;
    precise float two_t = 2.0 * t;
    precise float shape = 3.0 - two_t;
    precise float ease = tt * shape;
    precise float result = 1.0 - ease;
    return result;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void edit_init(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    const uint i = index_of(id.x, id.y);
    g_base[i] = g_heights[i];
    g_paint[i] = PAINT_DEFAULT;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void edit_pointwise(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    const uint i = index_of(id.x, id.y);
    const float2 p = texel_position(id.x, id.y);
    float h = g_heights[i];
    uint paint = g_paint[i];
    for (uint k = 0; k < pc.count; ++k) {
        const Stamp s = g_stamps[pc.first + k];
        if (!in_bounds(s, p)) continue;
        const float c = coverage(s, p);
        if (c <= 0.0) continue;
        precise float a = c * s.strength;
        if (s.op == OP_FLATTEN) {
            precise float dx = p.x - s.pivot.x;
            precise float dz = p.y - s.pivot.y;
            precise float sx = s.slope.x * dx;
            precise float sz = s.slope.y * dz;
            precise float t0 = s.height + sx;
            precise float target = t0 + sz;
            h = lerp_ref(h, target, a);
        } else if (s.op == OP_PAINT) {
            const uint shift = 8u * s.channel;
            precise float current = float((paint >> shift) & 0xFFu) * INV_255;
            const float v = lerp_ref(current, s.value, a);
            precise float scaled = v * 255.0;
            precise float rounded = scaled + 0.5;
            const uint byte = uint(clamp(rounded, 0.0, 255.0));
            paint = (paint & ~(0xFFu << shift)) | (byte << shift);
        } else { // raise / lower (smooth stamps never reach this kernel)
            precise float delta = s.amount * a;
            precise float raised = h + delta;
            h = raised;
        }
    }
    g_heights[i] = h;
    g_paint[i] = paint;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void edit_copy(uint3 id : SV_DispatchThreadID) {
    if (!inside(id)) return;
    const uint i = index_of(id.x, id.y);
    g_scratch[i] = g_heights[i];
}

[shader("compute")]
[numthreads(8, 8, 1)]
void edit_smooth(uint3 id : SV_DispatchThreadID) {
    // Tile-border texels are never smoothed: neighbouring tiles share them.
    if (id.x < 1 || id.y < 1 || id.x + 1 >= pc.res || id.y + 1 >= pc.res) return;
    const Stamp s = g_stamps[pc.first];
    const float2 p = texel_position(id.x, id.y);
    if (!in_bounds(s, p)) return;
    const float c = coverage(s, p);
    if (c <= 0.0) return;
    const uint x = id.x;
    const uint z = id.y;
    precise float row0 = g_scratch[index_of(x - 1, z - 1)] + 2.0 * g_scratch[index_of(x, z - 1)] +
                         g_scratch[index_of(x + 1, z - 1)];
    precise float row1 = g_scratch[index_of(x - 1, z)] + 2.0 * g_scratch[index_of(x, z)] +
                         g_scratch[index_of(x + 1, z)];
    precise float row2 = g_scratch[index_of(x - 1, z + 1)] + 2.0 * g_scratch[index_of(x, z + 1)] +
                         g_scratch[index_of(x + 1, z + 1)];
    precise float blur = (row0 + 2.0 * row1 + row2) * 0.0625;
    const uint i = index_of(x, z);
    precise float a = c * s.strength;
    g_heights[i] = lerp_ref(g_scratch[i], blur, a);
}
