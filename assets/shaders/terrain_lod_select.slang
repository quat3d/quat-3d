// terrain_lod_select.slang — GPU CDLOD quadtree selection (ROADMAP R27.2).
//
// Strugar's LODSelect (F. Strugar, "Continuous Distance-Dependent Level of
// Detail for Rendering Heightmaps", JGGGT 14(4), 2009), breadth-first: one
// workgroup per view (0 = camera, 1 = shadow casters) walks the quadtree
// level by level through ping-pong node lists. Per node: its box (lattice
// rect x the composite height bounds from the per-page min/max pyramids),
// frustum test (the whole subtree), then
//   - outside range[l]: only roots get here — dropped with a far field,
//     drawn whole in a bounded (tile) world;
//   - leaf, or outside range[l - 1]: drawn whole (four patches);
//   - else each child inside range[l - 1] is visited, each other one's
//     quadrant is drawn at level l.
// Patches go to a scratch list, are counted per bucket (one per loaded tile,
// plus the far bucket), prefix-summed and scattered so each bucket's patches
// are contiguous; one indexed indirect command per bucket draws them. The
// CPU reference is engine/terrain/cdlod.cpp (cdlod_select), operation for
// operation; tests/render/terrain_cdlod_gpu_test.cpp compares the two.

import terrain_cdlod;

static const uint GROUP = 256;
static const uint PATCH_INDICES = CDLOD_PATCH_QUADS * CDLOD_PATCH_QUADS * 6;

StructuredBuffer<CdlodFrame>        g_frame;
StructuredBuffer<float2>            g_bounds;  // per-page min/max pyramids
RWStructuredBuffer<int4>            g_nodes;   // views x 2 x CDLOD_NODE_CAPACITY
RWStructuredBuffer<CdlodPatch>      g_scratch; // views x CDLOD_PATCH_CAPACITY, unsorted
RWStructuredBuffer<CdlodPatch>      g_patches; // views x CDLOD_PATCH_CAPACITY, by bucket
RWStructuredBuffer<CdlodViewDraws>   g_draws;   // views
RWStructuredBuffer<CdlodViewOffsets> g_offsets; // views

groupshared uint s_next;
groupshared uint s_emitted;
groupshared uint s_dropped;
groupshared uint s_count[CDLOD_BUCKETS];
groupshared uint s_offset[CDLOD_BUCKETS];

static const float FLT_BIG = 3.402823e38;

struct Box {
    float3 lo;
    float3 hi;
}

uint bounds_level_offset(uint level) {
    uint offset = 0;
    for (uint k = 0; k < level; ++k) {
        const uint c = 64u >> k;
        offset += c * c;
    }
    return offset;
}

float2 merge(float2 a, float2 b) { return float2(min(a.x, b.x), max(a.y, b.y)); }

// query_page_bounds (height_pages.cpp): rect relative to O.
float2 page_bounds(CdlodHeader h, uint slot, float2 lo, float2 hi) {
    const CdlodPage pg = g_frame[0].pages[slot];
    if (pg.valid == 0) return float2(FLT_BIG, -FLT_BIG);
    const float last = float(pg.resolution - 1);
    const float2 org = float2(pg.origin - h.origin);
    const float2 t0 = clamp((lo - org) / pg.step, float2(0.0), float2(last));
    const float2 t1 = clamp((hi - org) / pg.step, float2(0.0), float2(last));
    const uint2 i0 = uint2(floor(t0));
    const uint2 i1 = uint2(ceil(t1));
    const uint span = max(i1.x - i0.x, i1.y - i0.y);
    uint level = 0;
    while (level + 1 < 7 && (pg.cell_texels << level) < span) ++level;
    const uint cell = pg.cell_texels << level;
    const uint n = 64u >> level;
    const uint2 c0 = min(i0 / cell, uint2(n - 1));
    const uint2 c1 = min(uint2(i1.x > i0.x ? i1.x - 1 : i0.x, i1.y > i0.y ? i1.y - 1 : i0.y) / cell,
                         uint2(n - 1));
    const uint base = pg.bounds_offset + bounds_level_offset(level);
    float2 mm = float2(FLT_BIG, -FLT_BIG);
    for (uint z = c0.y; z <= c1.y; ++z) {
        for (uint x = c0.x; x <= c1.x; ++x) mm = merge(mm, g_bounds[base + z * n + x]);
    }
    return mm;
}

// HeightComposite::bounds.
float2 composite_bounds(CdlodHeader h, float2 lo, float2 hi) {
    float2 mm = float2(FLT_BIG, -FLT_BIG);
    for (uint k = 0; k < h.far_count; ++k) {
        const uint slot = g_frame[0].far_pages[k];
        const CdlodPage pg = g_frame[0].pages[slot];
        const float2 org = float2(pg.origin - h.origin);
        const bool overlaps = hi.x >= org.x && hi.y >= org.y && lo.x <= org.x + pg.extent &&
                              lo.y <= org.y + pg.extent;
        if (!overlaps && k + 1 != h.far_count) continue;
        mm = merge(mm, page_bounds(h, slot, lo, hi));
    }
    const int2 t0 = max(cdlod_tile_of(h, lo), h.grid_origin);
    const int2 t1 = min(cdlod_tile_of(h, hi), h.grid_origin + int(CDLOD_TILE_GRID) - 1);
    for (int z = t0.y; z <= t1.y; ++z) {
        for (int x = t0.x; x <= t1.x; ++x) {
            const int cell = cdlod_tile_cell(h, int2(x, z));
            const int slot = cell < 0 ? -1 : g_frame[0].tile_page[cell];
            if (slot >= 0) mm = merge(mm, page_bounds(h, uint(slot), lo, hi));
        }
    }
    return mm;
}

// Eye-relative box of the lattice square [corner, corner + size] (corner
// absolute); false when no height data covers it.
bool node_box(CdlodHeader h, int2 corner, int size, out Box b) {
    const float2 lo = float2(corner - h.origin);
    const float2 hi = lo + float(size);
    const float2 mm = composite_bounds(h, lo, hi);
    b.lo = float3((lo.x - h.eye.x) * h.quad_m, mm.x - h.eye_height, (lo.y - h.eye.y) * h.quad_m);
    b.hi = float3((hi.x - h.eye.x) * h.quad_m, mm.y - h.eye_height, (hi.y - h.eye.y) * h.quad_m);
    if (h.planet_radius > 0.0) {
        // The curvature drop grows with horizontal distance (cdlod.cpp).
        const float2 nearest = max(max(b.lo.xz, -b.hi.xz), float2(0.0));
        const float2 farthest = max(abs(b.lo.xz), abs(b.hi.xz));
        b.lo.y -= cdlod_curvature_drop(length(farthest), h.planet_radius);
        b.hi.y -= cdlod_curvature_drop(length(nearest), h.planet_radius);
    }
    return mm.x <= mm.y;
}

float box_distance(Box b) { return length(max(max(b.lo, -b.hi), float3(0.0))); }

bool in_frustum(uint view, Box b) {
    for (uint i = 0; i < 6; ++i) {
        const float4 p = g_frame[0].planes[view * 6 + i];
        const float3 v = float3(p.x >= 0.0 ? b.hi.x : b.lo.x, p.y >= 0.0 ? b.hi.y : b.lo.y,
                                p.z >= 0.0 ? b.hi.z : b.lo.z);
        if (dot(p.xyz, v) + p.w < 0.0) return false;
    }
    return true;
}

bool far_field(CdlodHeader h) { return (h.flags & CDLOD_FLAG_FAR_FIELD) != 0 && h.far_count > 0; }

void emit(CdlodHeader h, uint view, int2 corner, uint level) {
    Box b;
    if (!node_box(h, corner, int(CDLOD_PATCH_QUADS << level), b)) return;
    if (!in_frustum(view, b)) return;
    if (far_field(h) && box_distance(b) > h.view_distance) return;
    uint bucket = CDLOD_FAR_BUCKET;
    if (level <= h.tile_level) {
        const float2 centre = float2(corner - h.origin) + 0.5;
        const int slot = cdlod_tile_slot_frame(h, cdlod_tile_of(h, centre));
        if (slot >= 0) bucket = uint(slot);
    }
    uint index;
    InterlockedAdd(s_emitted, 1, index);
    if (index >= CDLOD_PATCH_CAPACITY) {
        InterlockedAdd(s_dropped, 1);
        return;
    }
    CdlodPatch p;
    p.corner = corner;
    p.level = level;
    p.bucket = bucket;
    g_scratch[view * CDLOD_PATCH_CAPACITY + index] = p;
}

int cdlod_tile_slot_frame(CdlodHeader h, int2 tile) {
    const int cell = cdlod_tile_cell(h, tile);
    return cell < 0 ? -1 : g_frame[0].tile_page[cell];
}

void emit_whole(CdlodHeader h, uint view, int2 corner, uint level) {
    const int half = int(CDLOD_NODE_QUADS << level) / 2;
    emit(h, view, corner, level);
    emit(h, view, corner + int2(half, 0), level);
    emit(h, view, corner + int2(0, half), level);
    emit(h, view, corner + int2(half, half), level);
}

void push_node(uint view, uint list, int2 corner, uint level) {
    uint index;
    InterlockedAdd(s_next, 1, index);
    if (index >= CDLOD_NODE_CAPACITY) {
        InterlockedAdd(s_dropped, 1);
        return;
    }
    g_nodes[(view * 2 + list) * CDLOD_NODE_CAPACITY + index] = int4(corner, int(level), 0);
}

void visit(CdlodHeader h, uint view, uint next_list, int4 node, bool at_roots) {
    const int2 corner = node.xy;
    const uint level = uint(node.z);
    Box b;
    if (!node_box(h, corner, int(CDLOD_NODE_QUADS << level), b)) return;
    if (!in_frustum(view, b)) return;
    const float d = box_distance(b);
    if (far_field(h) && d > h.view_distance) return;
    if (d > g_frame[0].lod[level].x) {
        if (at_roots && h.force_roots != 0) emit_whole(h, view, corner, level);
        return;
    }
    if (level == 0 || d > g_frame[0].lod[level - 1].x) {
        emit_whole(h, view, corner, level);
        return;
    }
    const int half = int(CDLOD_NODE_QUADS << level) / 2;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            const int2 c = corner + int2(i * half, j * half);
            Box cb;
            if (!node_box(h, c, half, cb)) continue;
            if (box_distance(cb) <= g_frame[0].lod[level - 1].x) {
                push_node(view, next_list, c, level - 1);
            } else {
                emit(h, view, c, level);
            }
        }
    }
}

[shader("compute")]
[numthreads(GROUP, 1, 1)]
void compute_main(uint3 group : SV_GroupID, uint3 local : SV_GroupThreadID) {
    const uint view = group.x;
    const uint tid = local.x;
    const CdlodHeader h = g_frame[0].header;
    if (tid == 0) {
        s_emitted = 0;
        s_dropped = 0;
    }
    if (tid < CDLOD_BUCKETS) s_count[tid] = 0;

    // Roots into list 0.
    const uint roots = min(h.root_count, CDLOD_MAX_ROOTS);
    for (uint i = tid; i < roots; i += GROUP) {
        g_nodes[(view * 2) * CDLOD_NODE_CAPACITY + i] = g_frame[0].roots[i];
    }
    uint count = roots;
    uint list = 0;
    bool at_roots = true;
    DeviceMemoryBarrierWithGroupSync();
    while (count > 0) {
        if (tid == 0) s_next = 0;
        GroupMemoryBarrierWithGroupSync();
        for (uint i = tid; i < count; i += GROUP) {
            visit(h, view, 1 - list, g_nodes[(view * 2 + list) * CDLOD_NODE_CAPACITY + i], at_roots);
        }
        DeviceMemoryBarrierWithGroupSync();
        count = min(s_next, CDLOD_NODE_CAPACITY);
        list = 1 - list;
        at_roots = false;
        GroupMemoryBarrierWithGroupSync();
    }

    // Count per bucket, prefix-sum, scatter.
    const uint total = min(s_emitted, CDLOD_PATCH_CAPACITY);
    for (uint i = tid; i < total; i += GROUP) {
        InterlockedAdd(s_count[g_scratch[view * CDLOD_PATCH_CAPACITY + i].bucket], 1);
    }
    GroupMemoryBarrierWithGroupSync();
    if (tid == 0) {
        uint running = 0;
        for (uint b = 0; b < CDLOD_BUCKETS; ++b) {
            s_offset[b] = running;
            g_offsets[view].offsets[b] = running;
            CdlodDrawCommand cmd;
            cmd.index_count = PATCH_INDICES;
            cmd.instance_count = s_count[b];
            cmd.first_index = 0;
            cmd.vertex_offset = 0;
            cmd.first_instance = 0;
            g_draws[view].draws[b] = cmd;
            running += s_count[b];
        }
        g_offsets[view].total = running;
        g_offsets[view].overflow = s_dropped;
        g_offsets[view].pad = 0;
    }
    GroupMemoryBarrierWithGroupSync();
    for (uint i = tid; i < total; i += GROUP) {
        const CdlodPatch p = g_scratch[view * CDLOD_PATCH_CAPACITY + i];
        uint slot;
        InterlockedAdd(s_offset[p.bucket], 1, slot);
        g_patches[view * CDLOD_PATCH_CAPACITY + slot] = p;
    }
}
