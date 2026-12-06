// gi_probe_relocate.slang — probe relocation and classification of the
// R15 radiance cache (Majercik, Marrs, Spjut, McGuire, "Scaling Probe-Based
// Real-Time Dynamic Global Illumination for Production", JCGT 10(2), 2021,
// sec. 5), from this frame's fixed rays (gi_probe_trace.slang or any other
// tier's tracer).
//
// Relocation: a probe most of whose rays hit back faces sits inside
// geometry and moves through the nearest back face; one closer than a third
// of a spacing to a front face moves toward open space; otherwise it drifts
// back toward its lattice point. Offsets stay within 0.45 spacing of the
// lattice point, so the 8-probe interpolation cell stays valid.
// Classification: a probe inside geometry, or with no surface within its
// cell's reach, is inactive — sampling skips it and tracing keeps only its
// fixed rays.
// Surfaces the voxel scene does not hold (blended and transmissive draws: a
// pane of glass, water) still shade from the cache, so a probe within one
// spacing of one of their world boxes (g_boxes) stays active too (#572).
// Classification exists to save rays in empty space (Majercik et al. 2021,
// sec. 5), not to switch off the probes next to geometry the frame draws.
// Probes that scrolled in (or every probe on a restart) start from their
// lattice point, active.

import probe_volume;

ConstantBuffer<ProbeVolumeConstants>    g_volume;
Texture2D                               g_rays; // rgb radiance, a hit distance
[format("rgba16f")] RWTexture2D<float4> g_probe_data; // xyz offset (spacings), a state
// Element 0: x the box count; box i: lo.xyz at 1 + 2 i, hi.xyz at 2 + 2 i.
StructuredBuffer<float4>                g_boxes;

static const float BACKFACE_FRACTION = 0.25;
static const float MIN_FRONTFACE_SPACINGS = 0.3;
static const float MAX_OFFSET_SPACINGS = 0.45;

[shader("compute")]
[numthreads(64, 1, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    ProbeVolumeConstants c = g_volume;
    uint index = tid.x;
    if (index >= probe_total(c)) return;
    ProbeRef probe = probe_of_linear(c, index);
    int3 local = probe_local_of_slot(c, probe);
    int2 texel = probe_tile(c, probe);
    bool entering = probe_restarts(c, probe.level, local);
    // Probes not traced this frame keep their position and state; one that
    // has no history yet (its slot holds the probe that left) waits for its
    // phase UNSET, which lookups skip (#670).
    if (!probe_updates(c, probe.level, local)) {
        if (entering) g_probe_data[texel] = float4(0.0, 0.0, 0.0, PROBE_UNSET);
        return;
    }
    float4 stored = entering ? float4(0.0, 0.0, 0.0, PROBE_UNSET) : g_probe_data[texel];
    // History starts now: from the lattice point, active.
    bool start = probe_is_unset(stored);
    float4 data = start ? float4(0.0, 0.0, 0.0, PROBE_ACTIVE) : stored;
    float spacing = c.levels[probe.level].spacing.x;

    int backfaces = 0;
    int closest_back = -1;
    int closest_front = -1;
    int farthest_front = -1;
    float back_dist = 1e30;
    float front_dist = 1e30;
    float far_dist = 0.0;
    bool near_surface = false;
    for (int i = 0; i < PROBE_FIXED_RAYS; ++i) {
        float t = g_rays.Load(int3(probe_ray_texel(c, index, uint(i)), 0)).a;
        float3 dir = probe_ray_direction(c, uint(i));
        if (t < 0.0) {
            ++backfaces;
            float d = -t / PROBE_BACKFACE_SCALE;
            if (d < back_dist) {
                back_dist = d;
                closest_back = i;
            }
            continue;
        }
        if (t < front_dist) {
            front_dist = t;
            closest_front = i;
        }
        if (t > far_dist) {
            far_dist = t;
            farthest_front = i;
        }
        // A surface within the probe's interpolation cells (one spacing
        // along every axis) needs this probe.
        float3 reach = abs(dir * min(t, 1e6));
        if (all(reach <= spacing)) near_surface = true;
    }
    bool inside = float(backfaces) > BACKFACE_FRACTION * float(PROBE_FIXED_RAYS);

    float3 offset = data.xyz * spacing; // metres
    if (c.params.z > 0.5) {
        float min_front = MIN_FRONTFACE_SPACINGS * spacing;
        float3 moved = offset;
        bool move = false;
        if (inside && closest_back >= 0) {
            moved = offset + probe_ray_direction(c, uint(closest_back)) * (back_dist + 0.5 * min_front);
            move = true;
        } else if (closest_front >= 0 && front_dist < min_front) {
            float3 to_closest = probe_ray_direction(c, uint(closest_front));
            float3 to_farthest = probe_ray_direction(c, uint(farthest_front));
            if (dot(to_closest, to_farthest) <= 0.5) {
                moved = offset + to_farthest * min(far_dist, 0.5 * spacing) * 0.25;
                move = true;
            }
        } else if (front_dist > min_front && length(offset) > 0.0) {
            // Room to spare: drift back toward the lattice point.
            float back = min(front_dist - min_front, length(offset)) * 0.1;
            moved = offset - normalize(offset) * back;
            move = true;
        }
        // Clamp, not reject: a move past the limit still goes as far as the
        // limit allows (Majercik et al. 2021, sec. 5.2). Rejecting it left a
        // probe inside a thin slab forever: the backface distance is
        // quantised to the voxel exit (a 0.1 m floor in a 0.5 m voxel reads
        // as 0.5 m), the move overshot the limit and was dropped, and the
        // probe stayed buried and switched off (#413).
        if (move) {
            const float limit = MAX_OFFSET_SPACINGS * spacing;
            offset = clamp(moved, -limit, limit);
        }
    } else {
        offset = float3(0.0, 0.0, 0.0);
    }

    // A box the voxel scene lacks within one spacing (Chebyshev distance
    // from the probe, wherever relocation put it) keeps the probe on.
    bool near_box = false;
    float3 at = probe_lattice_position(c, probe.level, local) + offset;
    uint box_count = uint(g_boxes[0].x);
    for (uint b = 0; b < box_count; ++b) {
        float3 lo = g_boxes[1 + 2 * b].xyz;
        float3 hi = g_boxes[2 + 2 * b].xyz;
        float3 gap = max(max(lo - at, at - hi), float3(0.0, 0.0, 0.0));
        if (max(gap.x, max(gap.y, gap.z)) <= spacing) near_box = true;
    }
    float state = PROBE_ACTIVE;
    if (c.params.w > 0.5 && (inside || (!near_surface && !near_box))) state = PROBE_INACTIVE;
    // The blend passes of this frame start such a probe's history.
    if (start) state = state > 0.5 ? PROBE_FRESH_INACTIVE : PROBE_FRESH_ACTIVE;
    g_probe_data[texel] = float4(offset / spacing, state);
}
