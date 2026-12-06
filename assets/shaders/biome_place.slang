// biome_place.slang — the GPU biome placement pass (ROADMAP R14.4;
// renderer/biome_place_pass.hpp). One dispatch per (block, recipe) job, one
// workgroup per 256-cell segment of the job's lattice range (z-major, as the
// CPU reference walks it):
//   count_main  how many candidates of each segment are placed
//               (g_counts[segment_base + segment]), read back by the CPU;
//   write_main  places them: an exclusive scan inside the segment plus the
//               segment's offset (the CPU's prefix of the counts) gives each
//               placement its index in the job, stored through the job's
//               chunk table, so a job's instances are in lattice order.
// Both evaluate lib/biome_common.slang, which matches the CPU reference bit
// for bit; placement per block within a camera range follows van Muijden,
// "GPU-Based Procedural Placement in Horizon Zero Dawn", GDC 2017.
// Loaded with strict float.

import biome_common;

static const uint k_segment = 256u;
static const uint k_chunk_instances = 1024u; // scene::k_biome_chunk_instances
static const uint k_max_tiles = 32u;          // renderer::biome_place_max_tiles

// engine::renderer::BiomePassTile (48 bytes).
struct PassTile {
    float3 origin;
    float  size;
    float  inv_texel;
    float  texel;
    int    top;
    uint   has_fields;
    uint   pad0;
    uint   pad1;
    uint   pad2;
    uint   pad3;
};

// engine::renderer::BiomePassJob (48 bytes).
struct PassJob {
    uint   recipe;
    int    x0;
    int    z0;
    uint   nx;
    uint   nz;
    uint   segment_base;
    uint   chunk_base;
    uint   pad0;
    float2 block_lo;
    float2 block_hi;
};

struct PassPush {
    uint seed;
    uint recipe_count;
    uint tile_count;
    uint job;
};
[[vk::push_constant]] PassPush pc;

StructuredBuffer<BiomeRecipeGpu> g_recipes;
StructuredBuffer<PassTile>       g_tiles;
StructuredBuffer<PassJob>        g_jobs;
Texture2D<float>                 g_heights[k_max_tiles];
Texture2D<float4>                g_fields[k_max_tiles];
RWStructuredBuffer<uint>         g_counts;  // count_main: per segment
StructuredBuffer<uint>           g_offsets; // write_main: per segment, exclusive prefix
StructuredBuffer<uint>           g_chunks;  // write_main: chunk table
RWStructuredBuffer<float4>       g_instances; // the pool: (position, scale), rotation

BiomeTile tile_of(PassTile p) {
    BiomeTile t;
    t.origin = p.origin;
    t.size = p.size;
    t.inv_texel = p.inv_texel;
    t.texel = p.texel;
    t.top = p.top;
    t.has_fields = p.has_fields;
    return t;
}

struct PassTiles : IBiomeTiles {
    bool owner(float2 xz, out BiomeTile tile, out uint slot) {
        for (uint i = 0u; i < pc.tile_count; ++i) {
            const PassTile p = g_tiles[i];
            const float2 lo = float2(p.origin.x, p.origin.z);
            const float2 hi = lo + float2(p.size, p.size);
            if (xz.x >= lo.x && xz.x < hi.x && xz.y >= lo.y && xz.y < hi.y) {
                tile = tile_of(p);
                slot = i;
                return true;
            }
        }
        tile = tile_of(g_tiles[0]);
        slot = 0u;
        return false;
    }
    float height_texel(uint slot, int x, int z) {
        return g_heights[NonUniformResourceIndex(slot)].Load(int3(x, z, 0));
    }
    float4 field_texel(uint slot, int x, int z) {
        // The CPU decodes the 16-bit words as c * (1 / 65535); the sampler's
        // UNORM conversion need not round the same, so recover c exactly
        // (its error is far below 0.5) and decode it the CPU's way.
        const float4 f = g_fields[NonUniformResourceIndex(slot)].Load(int3(x, z, 0));
        const float inv = asfloat(0x37800080u); // float(1.0f / 65535.0f)
        return round(f * 65535.0) * inv;
    }
};

// Whether lattice cell `i` of `job` is placed, and where.
bool place_cell(PassJob job, uint i, out BiomePlacementGpu placed) {
    placed = (BiomePlacementGpu)0;
    if (i >= job.nx * job.nz) return false;
    const BiomeRecipeGpu r = g_recipes[job.recipe];
    const int ix = job.x0 + int(i % job.nx);
    const int iz = job.z0 + int(i / job.nx);
    const BiomeCandidate c = biome_candidate(pc.seed, r, ix, iz);
    if (c.xz.x < job.block_lo.x || c.xz.x >= job.block_hi.x || c.xz.y < job.block_lo.y ||
        c.xz.y >= job.block_hi.y) {
        return false; // another block's
    }
    PassTiles tiles;
    BiomeTile t;
    uint slot;
    if (!tiles.owner(c.xz, t, slot)) return false; // its ground is not resident
    const BiomeGroundSample g = biome_sample_ground(tiles, slot, t, c.xz);
    if (!(biome_unit(c.hash.z) < biome_weight(r, pc.seed, c.xz, g))) return false;
    if (biome_contest(tiles, g_recipes, pc.recipe_count, pc.seed, job.recipe, c.xz) != BIOME_CLEAR) return false;
    placed = biome_placement(r, c.hash, float3(c.xz.x, g.height, c.xz.y), g.normal);
    return true;
}

groupshared uint gs_sum;
groupshared uint gs_scan[k_segment];

[shader("compute")]
[numthreads(256, 1, 1)]
void count_main(uint3 group : SV_GroupID, uint local : SV_GroupIndex) {
    const PassJob job = g_jobs[pc.job];
    if (local == 0u) gs_sum = 0u;
    GroupMemoryBarrierWithGroupSync();
    BiomePlacementGpu p;
    if (place_cell(job, group.x * k_segment + local, p)) InterlockedAdd(gs_sum, 1u);
    GroupMemoryBarrierWithGroupSync();
    if (local == 0u) g_counts[job.segment_base + group.x] = gs_sum;
}

[shader("compute")]
[numthreads(256, 1, 1)]
void write_main(uint3 group : SV_GroupID, uint local : SV_GroupIndex) {
    const PassJob job = g_jobs[pc.job];
    BiomePlacementGpu p;
    const bool placed = place_cell(job, group.x * k_segment + local, p);
    // Inclusive Hillis-Steele scan of the placed flags.
    gs_scan[local] = placed ? 1u : 0u;
    GroupMemoryBarrierWithGroupSync();
    for (uint step = 1u; step < k_segment; step <<= 1u) {
        const uint add = local >= step ? gs_scan[local - step] : 0u;
        GroupMemoryBarrierWithGroupSync();
        gs_scan[local] += add;
        GroupMemoryBarrierWithGroupSync();
    }
    if (!placed) return;
    const uint index = g_offsets[job.segment_base + group.x] + gs_scan[local] - 1u;
    const uint chunk = g_chunks[job.chunk_base + index / k_chunk_instances];
    const uint at = chunk * k_chunk_instances + index % k_chunk_instances;
    g_instances[2u * at] = float4(p.position, p.scale);
    g_instances[2u * at + 1u] = p.rotation;
}
