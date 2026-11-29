// terrain_cdlod.slang — the CDLOD terrain's data contract, composite height
// and vertex morph (ROADMAP R27.2), shared by the selection compute
// (terrain_lod_select.slang), the GBuffer draw (terrain.slang) and the shadow
// draw (terrain_shadow.slang), so every pass builds identical geometry.
//
// F. Strugar, "Continuous Distance-Dependent Level of Detail for Rendering
// Heightmaps", JGGGT 14(4), 2009 — selection by 3D distance against
// per-level ranges, vertex morphing of odd grid coordinates.
//
// The CPU reference is engine/terrain/height_pages.hpp (H, page sampling)
// and engine/terrain/cdlod.hpp (selection, morph); the structs mirror
// src/renderer/terrain_cdlod_layout.hpp. Positions are CDLOD lattice units
// (one leaf quad) relative to the frame's tile-aligned origin O, so every
// coordinate a shared vertex is computed from is a small exact float: two
// patches evaluating the same lattice point get bit-identical heights.

public static const uint CDLOD_MAX_PAGES = 128;
public static const uint CDLOD_MAX_FAR = 4;
public static const uint CDLOD_TILE_GRID = 32;
public static const uint CDLOD_MAX_ROOTS = 1024;
public static const uint CDLOD_MAX_LEVELS = 16;
public static const uint CDLOD_VIEWS = 2;
public static const uint CDLOD_FAR_BUCKET = 128;
public static const uint CDLOD_BUCKETS = 129;
public static const uint CDLOD_PATCH_CAPACITY = 16384;
public static const uint CDLOD_NODE_CAPACITY = 8192;
public static const uint CDLOD_PATCH_QUADS = 16;
public static const uint CDLOD_NODE_QUADS = 32;
public static const uint CDLOD_FLAG_FAR_FIELD = 1;

// Mirrors cdlod_gpu::PageGpu (32 bytes).
public struct CdlodPage {
    public int2  origin;        // lattice index of texel (0, 0), absolute
    public float step;          // lattice units per texel
    public uint  resolution;
    public uint  bounds_offset; // float2 entries into the bounds buffer
    public uint  cell_texels;
    public float extent;
    public uint  valid;
}

// Mirrors cdlod_gpu::HeaderGpu (80 bytes).
public struct CdlodHeader {
    public int2  origin;        // O, tile-aligned (absolute lattice)
    public float2 eye;          // eye lattice position relative to O
    public float eye_height;    // metres, terrain-local
    public float quad_m;
    public float near_band;     // lattice units
    public float far_band_fraction;
    public int   quads_per_tile;
    public uint  far_count;
    public uint  tile_level;
    public uint  top_level;
    public int2  grid_origin;   // tile coordinate of lookup cell (0, 0)
    public uint  flags;
    public float view_distance;
    public uint  root_count;
    public uint  force_roots;
    public float planet_radius; // far-field curvature (m); 0 = flat
    public uint  pad1;
}

// Mirrors cdlod_gpu::FrameGpu (29088 bytes).
public struct CdlodFrame {
    public CdlodHeader header;
    public float2 lod[CDLOD_MAX_LEVELS];     // x range, y morph start (metres)
    public float4 planes[CDLOD_VIEWS * 6];   // eye-relative metres, inward
    public uint   far_pages[CDLOD_MAX_FAR];  // finest first
    public int    tile_page[CDLOD_TILE_GRID * CDLOD_TILE_GRID]; // page slot or -1
    public float  tile_presence[CDLOD_TILE_GRID * CDLOD_TILE_GRID];
    public CdlodPage pages[CDLOD_MAX_PAGES];
    public int4   roots[CDLOD_MAX_ROOTS];    // xy corner (absolute), z level
}

// Mirrors cdlod_gpu::PatchGpu (16 bytes).
public struct CdlodPatch {
    public int2 corner; // absolute lattice index
    public uint level;
    public uint bucket;
}

// Mirrors cdlod_gpu::DrawCommandGpu: VkDrawIndexedIndirectCommand.
public struct CdlodDrawCommand {
    public uint index_count;
    public uint instance_count;
    public uint first_index;
    public int  vertex_offset;
    public uint first_instance;
}

// Mirrors cdlod_gpu::ViewDrawsGpu (2580 bytes): one command per bucket.
public struct CdlodViewDraws {
    public CdlodDrawCommand draws[CDLOD_BUCKETS];
}

// Mirrors cdlod_gpu::ViewOffsetsGpu (528 bytes).
public struct CdlodViewOffsets {
    public uint offsets[CDLOD_BUCKETS];
    public uint total;
    public uint overflow;
    public uint pad;
}

// Where a pass reads the frame and the height pages from.
public interface ICdlodData {
    CdlodHeader header();
    float2 lod(uint level);
    uint far_page(uint i);
    int tile_page(uint cell);
    float tile_presence(uint cell);
    CdlodPage page(uint slot);
    float texel(uint slot, int2 t); // Load() of a page texel
}

public float cdlod_lerp(float a, float b, float t) { return a + t * (b - a); }

// smoothstep(0, edge1, x), as height_pages.cpp writes it.
public float cdlod_smooth01(float edge1, float x) {
    const float t = clamp(x / edge1, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// Bilinear height of page `slot` at `p` (relative to O), clamped.
public float cdlod_page_sample<D : ICdlodData>(D d, CdlodHeader h, uint slot, float2 p) {
    const CdlodPage pg = d.page(slot);
    const float last = float(pg.resolution - 1);
    const float2 org = float2(pg.origin - h.origin);
    const float2 t = clamp((p - org) / pg.step, float2(0.0), float2(last));
    const uint2 i0 = min(uint2(t), uint2(pg.resolution - 2));
    const float2 f = t - float2(i0);
    const int2 i = int2(i0);
    const float h00 = d.texel(slot, i);
    const float h10 = d.texel(slot, i + int2(1, 0));
    const float h01 = d.texel(slot, i + int2(0, 1));
    const float h11 = d.texel(slot, i + int2(1, 1));
    return cdlod_lerp(cdlod_lerp(h00, h10, f.x), cdlod_lerp(h01, h11, f.x), f.y);
}

// Tile containing `p` (absolute tile coordinate); O is tile-aligned.
public int2 cdlod_tile_of(CdlodHeader h, float2 p) {
    const float q = float(h.quads_per_tile);
    return h.origin / h.quads_per_tile + int2(floor(p / q));
}

// Lookup-grid cell of a tile, or -1 outside the grid.
public int cdlod_tile_cell(CdlodHeader h, int2 tile) {
    const int2 c = tile - h.grid_origin;
    if (any(c < int2(0)) || any(c >= int2(int(CDLOD_TILE_GRID)))) return -1;
    return c.y * int(CDLOD_TILE_GRID) + c.x;
}

// Page slot of a loaded tile, or -1.
public int cdlod_tile_slot<D : ICdlodData>(D d, CdlodHeader h, int2 tile) {
    const int cell = cdlod_tile_cell(h, tile);
    return cell < 0 ? -1 : d.tile_page(uint(cell));
}

// w(p): the near tiles' weight (1 without a far field).
public float cdlod_near_weight<D : ICdlodData>(D d, CdlodHeader h, float2 p) {
    if ((h.flags & CDLOD_FLAG_FAR_FIELD) == 0 || h.far_count == 0) return 1.0;
    const int2 c = cdlod_tile_of(h, p);
    const float q = float(h.quads_per_tile);
    float w = 1.0;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int2 t = c + int2(dx, dz);
            const int cell = cdlod_tile_cell(h, t);
            float presence = 0.0;
            if (cell >= 0 && d.tile_page(uint(cell)) >= 0) presence = d.tile_presence(uint(cell));
            if (presence >= 1.0) continue;
            const float2 lo = float2(t * h.quads_per_tile - h.origin);
            const float2 off = max(max(lo - p, p - (lo + q)), float2(0.0));
            const float ramp = cdlod_smooth01(h.near_band, sqrt(off.x * off.x + off.y * off.y));
            w = min(w, max(presence, ramp));
        }
    }
    return w;
}

// Far level k's blend weight at p (1 for the coarsest).
public float cdlod_far_weight<D : ICdlodData>(D d, CdlodHeader h, uint k, float2 p) {
    if (k + 1 == h.far_count) return 1.0;
    const CdlodPage pg = d.page(d.far_page(k));
    const float2 lo = float2(pg.origin - h.origin);
    const float2 inside = min(p - lo, (lo + pg.extent) - p);
    return cdlod_smooth01(pg.extent * h.far_band_fraction, min(inside.x, inside.y));
}

// The finest far level with weight 1 at p: the coarse -> fine blend starts
// there (coarser levels would be overwritten by a lerp of 1), so a pixel
// inside one level samples that level only.
public uint cdlod_far_start<D : ICdlodData>(D d, CdlodHeader h, float2 p) {
    uint k = 0;
    while (k + 1 < h.far_count && cdlod_far_weight(d, h, k, p) < 1.0) ++k;
    return k;
}

// F(p): far levels blended coarse -> fine (HeightComposite::far_height).
public float cdlod_far_height<D : ICdlodData>(D d, CdlodHeader h, float2 p) {
    if (h.far_count == 0) return 0.0;
    const uint start = cdlod_far_start(d, h, p);
    float f = cdlod_page_sample(d, h, d.far_page(start), p);
    for (int k = int(start) - 1; k >= 0; --k) {
        const float v = cdlod_far_weight(d, h, uint(k), p);
        if (v <= 0.0) continue;
        f = cdlod_lerp(f, cdlod_page_sample(d, h, d.far_page(uint(k)), p), v);
    }
    return f;
}

public float cdlod_near_height<D : ICdlodData>(D d, CdlodHeader h, float2 p) {
    const int slot = cdlod_tile_slot(d, h, cdlod_tile_of(h, p));
    return slot < 0 ? 0.0 : cdlod_page_sample(d, h, uint(slot), p);
}

// H(p), metres (terrain-local).
public float cdlod_height<D : ICdlodData>(D d, CdlodHeader h, float2 p) {
    if ((h.flags & CDLOD_FLAG_FAR_FIELD) == 0 || h.far_count == 0) return cdlod_near_height(d, h, p);
    const float w = cdlod_near_weight(d, h, p);
    if (w <= 0.0) return cdlod_far_height(d, h, p);
    if (w >= 1.0) return cdlod_near_height(d, h, p);
    return cdlod_lerp(cdlod_far_height(d, h, p), cdlod_near_height(d, h, p), w);
}

// Lattice spacing of the finest source at `p`: normals use it (with the
// pixel footprint) so they come from the data, not from the patch's LOD.
public float cdlod_source_step<D : ICdlodData>(D d, CdlodHeader h, float2 p) {
    if (cdlod_near_weight(d, h, p) >= 0.5) {
        const int slot = cdlod_tile_slot(d, h, cdlod_tile_of(h, p));
        if (slot >= 0) return d.page(uint(slot)).step;
    }
    for (uint k = 0; k < h.far_count; ++k) {
        const CdlodPage pg = d.page(d.far_page(k));
        const float2 lo = float2(pg.origin - h.origin);
        const float2 inside = min(p - lo, (lo + pg.extent) - p);
        if (min(inside.x, inside.y) > pg.extent * h.far_band_fraction * 0.5) return pg.step;
    }
    return h.far_count > 0 ? d.page(d.far_page(h.far_count - 1)).step : 1.0;
}

// Central differences (h(p - e x) - h(p + e x), h(p - e z) - h(p + e z)) of one page.
float2 cdlod_page_diff<D : ICdlodData>(D d, CdlodHeader h, uint slot, float2 p, float e) {
    return float2(cdlod_page_sample(d, h, slot, p - float2(e, 0.0)) -
                      cdlod_page_sample(d, h, slot, p + float2(e, 0.0)),
                  cdlod_page_sample(d, h, slot, p - float2(0.0, e)) -
                      cdlod_page_sample(d, h, slot, p + float2(0.0, e)));
}

// World-space normal of H at `p` from central differences `e` lattice units
// apart. The blend weights (near window, far levels) are taken at `p` and held
// over the stencil — they vary over hundreds of metres, the stencil spans a
// few texels — so each source is differenced once instead of evaluating the
// whole composite four times.
public float3 cdlod_normal<D : ICdlodData>(D d, CdlodHeader h, float2 p, float e) {
    const bool far = (h.flags & CDLOD_FLAG_FAR_FIELD) != 0 && h.far_count > 0;
    const float w = far ? cdlod_near_weight(d, h, p) : 1.0;
    float2 g = float2(0.0);
    if (w > 0.0) {
        const int slot = cdlod_tile_slot(d, h, cdlod_tile_of(h, p));
        if (slot >= 0) g = cdlod_page_diff(d, h, uint(slot), p, e);
    }
    if (w < 1.0) {
        const uint start = cdlod_far_start(d, h, p);
        float2 gf = cdlod_page_diff(d, h, d.far_page(start), p, e);
        for (int k = int(start) - 1; k >= 0; --k) {
            const float v = cdlod_far_weight(d, h, uint(k), p);
            if (v <= 0.0) continue;
            gf = lerp(gf, cdlod_page_diff(d, h, d.far_page(uint(k)), p, e), v);
        }
        g = lerp(gf, g, w);
    }
    return normalize(float3(g.x, 2.0 * e * h.quad_m, g.y));
}

// engine::terrain::cdlod_curvature_drop: how far a point d metres
// (horizontally) from the eye sits below the eye's tangent plane on a planet
// of radius R — R - sqrt(R² - d²) in its cancellation-free form d² / (R +
// sqrt(R² - d²)) — faded in between 1 and 4 km so the near tiles (and the
// flat physics under them) stay flat. Planetary terrain on a sphere tangent
// to the viewer (Outerra, B. Kemen; Bruneton & Neyret 2008's ground model).
public static const float CDLOD_CURVATURE_START = 1000.0;
public static const float CDLOD_CURVATURE_FULL = 4000.0;

public float cdlod_curvature_drop(float d, float radius) {
    if (radius <= 0.0) return 0.0;
    const float dd = min(d, radius);
    const float drop = dd * dd / (radius + sqrt(radius * radius - dd * dd));
    const float t = clamp((d - CDLOD_CURVATURE_START) /
                              (CDLOD_CURVATURE_FULL - CDLOD_CURVATURE_START),
                          0.0, 1.0);
    return drop * (t * t * (3.0 - 2.0 * t));
}

// H at `p` lowered by the curvature drop (what every pass draws).
public float cdlod_curved_height<D : ICdlodData>(D d, CdlodHeader h, float2 p) {
    const float2 off = (p - h.eye) * h.quad_m;
    return cdlod_height(d, h, p) - cdlod_curvature_drop(length(off), h.planet_radius);
}

public struct CdlodVertex {
    public float2 lattice; // morphed, relative to O
    public float  height;  // metres, terrain-local, curvature drop applied
    public float  morph;
    // Eye-relative metres (the camera-relative position, y up).
    public float3 eye_relative(CdlodHeader h) {
        return float3((lattice.x - h.eye.x) * h.quad_m, height - h.eye_height,
                      (lattice.y - h.eye.y) * h.quad_m);
    }
}

// Grid vertex (gx, gz) in [0, 16]² of `patch`, morphed (Strugar §2.3): odd
// grid coordinates slide onto their lower even neighbour by k.
public CdlodVertex cdlod_vertex<D : ICdlodData>(D d, CdlodHeader h, CdlodPatch patch, uint gx,
                                                uint gz) {
    const float spacing = float(1u << patch.level);
    float2 p = float2(patch.corner - h.origin) + float2(float(gx), float(gz)) * spacing;
    const float h0 = cdlod_curved_height(d, h, p);
    const float3 rel = float3((p.x - h.eye.x) * h.quad_m, h0 - h.eye_height,
                              (p.y - h.eye.y) * h.quad_m);
    const float dist = length(rel);
    const float2 lod = d.lod(patch.level);
    const float k = clamp((dist - lod.y) / (lod.x - lod.y), 0.0, 1.0);
    p.x -= float(gx & 1u) * spacing * k;
    p.y -= float(gz & 1u) * spacing * k;
    CdlodVertex v;
    v.lattice = p;
    v.height = cdlod_curved_height(d, h, p);
    v.morph = k;
    return v;
}

// Patch grid vertex of a vertex id (17 x 17, row-major).
public uint2 cdlod_grid_vertex(uint id) {
    const uint n = CDLOD_PATCH_QUADS + 1;
    return uint2(id % n, id / n);
}
