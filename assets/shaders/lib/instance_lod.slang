// instance_lod.slang — instance LOD selection and history (ROADMAP R9.4.2).
//
// Mirrors engine/renderer/instance_lod.hpp (select_lod, lod_step and the
// history word) operation for operation; the contract, the crossfade and the
// hysteresis band are described there.

public static const uint MAX_LODS = 4;
public static const uint LOD_FULL = 4095; // instance_lod.hpp lod_fade_full

// Bucket of a level: solid (plain pipelines) or fading (dithered).
public uint solid_bucket(uint lod) { return lod; }
public uint fading_bucket(uint lod) { return MAX_LODS + lod; }

// The level for `size` (biased) among `lod_count`; `current` < 0: none.
public uint select_lod(float size, int current, float3 thresholds, float hysteresis,
                       uint lod_count) {
    if (lod_count <= 1) return 0;
    uint lod = 0;
    for (uint i = 0; i + 1 < lod_count && i < MAX_LODS - 1; ++i) {
        float t = thresholds[i];
        bool coarser;
        if (current < 0) {
            coarser = size < t;
        } else if (uint(current) > i) {
            coarser = size <= t * (1.0 + hysteresis);
        } else {
            coarser = size < t * (1.0 - hysteresis);
        }
        if (coarser) lod = i + 1;
    }
    return lod;
}

// One instance's step in one view (instance_lod.hpp lod_step): the new
// history word (0 when `tag` is 0) and up to two entries (bucket, fade).
public struct LodStep {
    public uint  word;
    public uint  count;
    public uint2 buckets;
    public float2 fades;
}

public LodStep lod_step(float size, uint word, uint tag, uint frame, uint lod_count,
                        float3 thresholds, float hysteresis, uint fade_step) {
    uint levels = clamp(lod_count, 1u, MAX_LODS);
    uint h_tag = word & 0xFFFu;
    uint h_cur = (word >> 12) & 3u;
    uint h_prev = (word >> 14) & 3u;
    uint h_progress = (word >> 16) & 0xFFFu;
    uint h_stamp = (word >> 28) & 15u;
    bool keep = tag != 0;
    bool has = keep && h_tag == (tag & 0xFFFu) && h_stamp == ((frame - 1u) & 15u) &&
               h_cur < levels && h_prev < levels;
    uint lod = select_lod(size, has ? int(h_cur) : -1, thresholds, hysteresis, levels);
    uint cur;
    uint prev;
    uint progress;
    if (!has) {
        cur = lod;
        prev = lod;
        progress = LOD_FULL;
    } else if (lod == h_cur) {
        cur = h_cur;
        prev = h_prev;
        progress = min(LOD_FULL, h_progress + fade_step);
    } else if (lod == h_prev && h_progress < LOD_FULL) {
        cur = h_prev;
        prev = h_cur;
        progress = min(LOD_FULL, (LOD_FULL - h_progress) + fade_step);
    } else {
        cur = lod;
        prev = h_cur;
        progress = min(LOD_FULL, fade_step);
    }
    if (progress >= LOD_FULL) prev = cur;
    LodStep o;
    o.word = keep ? ((tag & 0xFFFu) | (cur << 12) | (prev << 14) | (progress << 16) |
                     ((frame & 15u) << 28))
                  : 0u;
    if (progress >= LOD_FULL) {
        o.count = 1;
        o.buckets = uint2(solid_bucket(cur), 0);
        o.fades = float2(1.0, 0.0);
    } else {
        float p = float(progress) / float(LOD_FULL);
        o.count = 2;
        o.buckets = uint2(fading_bucket(cur), fading_bucket(prev));
        o.fades = float2(p, -p);
    }
    return o;
}
