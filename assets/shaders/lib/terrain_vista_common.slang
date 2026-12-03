// terrain_vista_common.slang — the vista tile refinement on the GPU (ROADMAP
// R27.1): world map sampling (cubic B-spline), the derivative-damped ridged
// multifractal and the gully filter. A port of src/terrain/vista_synth.cpp
// (vista_height and world_at), operation for operation, with the same
// constants computed once on the CPU (VistaUniforms <- terrain::VistaShape)
// so neither side divides where the other multiplies. pow / sin / cos / sqrt
// and division are not correctly rounded on GPUs (an NVIDIA L4 put the base
// field 2.2 cm off the CPU, #392), so every such operation here comes from
// det_float.slang, which reproduces src/terrain/det_float.cpp bit for bit.
// Loaded with ShaderLoadOptions::strict_float, the kernels give the CPU's
// heights exactly (GpuTerrainVista tests).
//
// The module binds no resources: the world map and the permutation come in
// through IWorldMap and IPermutation.

import det_float;
import terrain_noise;

public interface IWorldMap {
    // Texel (x, z), clamped to the map by the caller.
    public float height(int x, int z);
    public float uplift(int x, int z);
    public float drainage(int x, int z);
    public float ridge(int x, int z);
}

// Mirrors TerrainVistaSynth's VistaUniforms (std140) / terrain::VistaShape.
public struct VistaShapeGpu {
    public float4 a;      // noise_scale, noise_per_m, cell_m, origin_m
    public float4 b;      // warp, relief_m, inv_relief, detail_m
    public float4 c;      // sharpness, damping, gullies, world_inv_cell
    public float4 d;      // world_centre, lacunarity, gain, -
    public float4 gully;  // gully wavelengths (m) x3, -
    public float4 igully; // their reciprocals x3, -
    public int4   e;      // octaves, world resolution, -, -
}

static const float k_ridged_mean = 0.3; // vista_synth.cpp k_ridged_mean
static const float k_two_pi = 6.28318530718;
static const float k_sixth = 1.0 / 6.0;

public struct WorldSampleGpu {
    public float  height;
    public float2 grad;
    public float  uplift;
    public float  drainage;
    public float  ridge;
}

void bspline(float t, out float4 w, out float4 d) {
    float t2 = t * t;
    float t3 = t2 * t;
    float u = 1.0 - t;
    w = float4(u * u * u * k_sixth, (3.0 * t3 - 6.0 * t2 + 4.0) * k_sixth,
               (-3.0 * t3 + 3.0 * t2 + 3.0 * t + 1.0) * k_sixth, t3 * k_sixth);
    d = float4(-0.5 * u * u, 1.5 * t2 - 2.0 * t, -1.5 * t2 + t + 0.5, 0.5 * t2);
}

float component(float4 v, int i) { return i == 0 ? v.x : (i == 1 ? v.y : (i == 2 ? v.z : v.w)); }

public WorldSampleGpu world_at<W : IWorldMap>(W world, VistaShapeGpu k, float2 p) {
    WorldSampleGpu s;
    int last = k.e.y - 1;
    float flast = float(last);
    float u = clamp(p.x * k.c.w + k.d.x, 0.0, flast);
    float v = clamp(p.y * k.c.w + k.d.x, 0.0, flast);
    float fu = floor(u);
    float fv = floor(v);
    int x0 = int(fu);
    int z0 = int(fv);
    float tu = u - fu;
    float tv = v - fv;
    float4 wx, dx, wz, dz;
    bspline(tu, wx, dx);
    bspline(tv, wz, dz);
    float h = 0.0;
    float hx = 0.0;
    float hz = 0.0;
    float a = 0.0;
    for (int b = 0; b < 4; ++b) {
        int zz = clamp(z0 - 1 + b, 0, last);
        float row = 0.0;
        float row_dx = 0.0;
        float drow = 0.0;
        for (int c = 0; c < 4; ++c) {
            int xx = clamp(x0 - 1 + c, 0, last);
            float sample = world.height(xx, zz);
            row += component(wx, c) * sample;
            row_dx += component(dx, c) * sample;
            drow += component(wx, c) * world.drainage(xx, zz);
        }
        h += component(wz, b) * row;
        hx += component(wz, b) * row_dx;
        hz += component(dz, b) * row;
        a += component(wz, b) * drow;
    }
    s.height = h;
    s.grad = float2(hx * k.c.w, hz * k.c.w);
    int x1 = min(x0 + 1, last);
    int z1 = min(z0 + 1, last);
    float u0 = world.uplift(x0, z0) * (1.0 - tu) + world.uplift(x1, z0) * tu;
    float u1 = world.uplift(x0, z1) * (1.0 - tu) + world.uplift(x1, z1) * tu;
    s.uplift = u0 * (1.0 - tv) + u1 * tv;
    float r0 = world.ridge(x0, z0) * (1.0 - tu) + world.ridge(x1, z0) * tu;
    float r1 = world.ridge(x0, z1) * (1.0 - tu) + world.ridge(x1, z1) * tu;
    s.ridge = r0 * (1.0 - tv) + r1 * tv;
    s.drainage = a;
    return s;
}

// vista_synth.cpp fbm_det: terrain_noise's fbm with its division by the
// amplitude total as det_rcp.
float fbm_det<P : IPermutation>(P perm, float2 p, int octaves, float lacunarity, float gain) {
    float value = 0.0;
    float amplitude = 0.5;
    float total = 0.0;
    for (int i = 0; i < octaves; ++i) {
        value += amplitude * gradient_noise(perm, p);
        total += amplitude;
        p *= lacunarity;
        amplitude *= gain;
    }
    return value * det_rcp(total);
}

public struct VistaTexelGpu {
    public float  height;
    public float2 grad;
    public float  drainage;
}

// vista_synth.cpp detail::vista_height at world texel lattice index g: the
// two stages below on the world sample there.
public VistaTexelGpu vista_height<P : IPermutation, W : IWorldMap>(P perm, W world,
                                                                   VistaShapeGpu k, int2 g) {
    float2 gf = float2(float(g.x), float(g.y));
    float2 local = float2(gf.x * k.a.z + k.a.w, gf.y * k.a.z + k.a.w);
    VistaTexelGpu t = vista_detail(perm, k, world_at(world, k, local), gf);
    vista_gullies(k, local, t.height, t.grad);
    return t;
}

// vista_synth.cpp detail::vista_detail: the warped, derivative-damped ridged
// detail on the world sample w at tile-lattice index gf.
public VistaTexelGpu vista_detail<P : IPermutation>(P perm, VistaShapeGpu k, WorldSampleGpu w,
                                                    float2 gf) {
    float altitude = clamp(w.height * k.b.z, 0.0, 1.0);
    float envelope = (0.08 + 0.92 * det_smoothstep(0.02, 0.45, altitude)) *
                     (0.55 + 0.45 * w.uplift) * (1.0 + 0.5 * w.ridge);
    float amp_m = k.b.w * envelope;

    float lacunarity = k.d.y;
    float gain = k.d.z;
    float2 p = float2(gf.x * k.a.x, gf.y * k.a.x);
    float2 q = p + k.b.x * float2(fbm_det(perm, p + float2(5.2, 1.3), 4, lacunarity, gain),
                                  fbm_det(perm, p + float2(9.7, 8.3), 4, lacunarity, gain));

    float2 slope = w.grad;
    float2 dgrad = float2(0.0, 0.0);
    float sum = 0.0;
    float total = 0.0;
    float amplitude = 0.5;
    float frequency = 1.0;
    float weight = 1.0;
    for (int o = 0; o < k.e.x; ++o) {
        NoiseSample n = gradient_noise_grad(perm, q * frequency + float2(1.7 * float(o)));
        float s = 1.0 - abs(n.value);
        float2 ds = n.value >= 0.0 ? -n.grad : n.grad;
        float e = o < 3 ? k.c.x : 2.0;
        float ridge;
        float s_e1;
        det_pow01_pair(s, e, ridge, s_e1);
        float dridge = e * s_e1;
        float r = ridge * weight;
        float to_slope = weight * amplitude * amp_m * frequency * k.a.y;
        slope += n.grad * to_slope;
        float damp = det_rcp(1.0 + k.c.y * (slope.x * slope.x + slope.y * slope.y));
        sum += amplitude * r * damp;
        dgrad += ds * (dridge * to_slope * damp);
        total += amplitude;
        weight = clamp(r * 2.0, 0.0, 1.0);
        frequency *= lacunarity;
        amplitude *= gain;
    }
    float inv_total = total > 0.0 ? det_rcp(total) : 0.0;
    VistaTexelGpu t;
    t.height = w.height + amp_m * (sum * inv_total - k_ridged_mean);
    t.grad = w.grad + dgrad * inv_total;
    t.drainage = w.drainage;
    return t;
}

// vista_synth.cpp detail::gully_point: cell c's jittered feature point (m).
// Each lane is its own scalar chain, here and in vista_gullies (#448): Apple's
// Metal compiler, behind MoltenVK, has dropped the z lane of this point's
// float2 arithmetic (c + 0.1 + 0.8 jitter, as optnone fma wrappers) in some
// kernels and not others, so no float2 arithmetic is left for it to split.
// Per lane the operations are the CPU's, so the bits are too.
public float2 gully_point(float2 c, uint octave, float wavelength) {
    uint ci = uint(int(c.x));
    uint cj = uint(int(c.y));
    uint h0 = hash_u32(ci * 73856093u ^ cj * 19349663u ^ octave * 83492791u);
    float jx = hash_unit(h0);
    float jz = hash_unit(hash_u32(h0));
    float px = (c.x + 0.1 + 0.8 * jx) * wavelength;
    float pz = (c.y + 0.1 + 0.8 * jz) * wavelength;
    return float2(px, pz);
}

// vista_synth.cpp detail::vista_gullies: the gully filter at local metres,
// updating the height and gradient in place. Scalar lanes, as gully_point.
public void vista_gullies(VistaShapeGpu k, float2 local, inout float height, inout float2 grad) {
    for (int o = 0; o < 3; ++o) {
        if (k.c.z <= 0.0) break;
        float gx = grad.x;
        float gz = grad.y;
        float len2 = gx * gx + gz * gz;
        if (len2 < 1e-8) break;
        float inv_len = det_rsqrt(len2);
        float across_x = -(gz * inv_len);
        float across_z = gx * inv_len;
        float inv_l = component(k.igully, o);
        float wavelength = component(k.gully, o);
        float cell_x = floor(local.x * inv_l);
        float cell_z = floor(local.y * inv_l);
        float v = 0.0;
        float dv_x = 0.0;
        float dv_z = 0.0;
        float wsum = 0.0;
        for (int j = -1; j <= 1; ++j) {
            for (int i = -1; i <= 1; ++i) {
                float2 point = gully_point(float2(cell_x + float(i), cell_z + float(j)), uint(o),
                                           wavelength);
                float off_x = (local.x - point.x) * inv_l;
                float off_z = (local.y - point.y) * inv_l;
                float d2 = off_x * off_x + off_z * off_z;
                // Weight exactly 0 at d2 >= 1; its +-0 terms change no bit
                // (vista_synth.cpp skips them too).
                if (d2 >= 1.0) continue;
                float fall = max(0.0, 1.0 - d2);
                float wgt = fall * fall;
                float phase = (off_x * across_x + off_z * across_z) * k_two_pi;
                float sin_phase;
                float cos_phase;
                det_sincos(phase, sin_phase, cos_phase);
                v += wgt * cos_phase;
                float s = wgt * -sin_phase * k_two_pi * inv_l;
                dv_x += s * across_x;
                dv_z += s * across_z;
                wsum += wgt;
            }
        }
        if (wsum <= 0.0) continue;
        float inv_w = det_rcp(wsum);
        float steep = det_smoothstep(0.08, 0.6, len2 * inv_len);
        float amp = k.c.z * 0.12 * wavelength * steep;
        height += amp * v * inv_w;
        float g = amp * inv_w;
        grad = float2(gx + g * dv_x, gz + g * dv_z);
    }
}
