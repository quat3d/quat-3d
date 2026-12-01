// ocean_assemble.slang — the FFT ocean's textures from the transformed
// spectra (R16.1, OceanSimPass). Per texel and cascade:
//
//   g_displacement  (lambda Dx, h, lambda Dz, 0)          metres
//   g_derivatives   (dh/dx, dh/dz, lambda dDx/dx, lambda dDz/dz)
//   g_turbulence    (foam, Jacobian, (dh/dx)^2, (dh/dz)^2)
//
// The squared slopes average down the mip chain next to the slopes, so a
// minified sample yields the slope variance it filtered away (LEAN mapping:
// Olano & Baker 2010), which shading turns into roughness.
//
// The Jacobian of the choppy map, J = (1 + l dDx/dx)(1 + l dDz/dz) -
// (l dDx/dz)^2 (Tessendorf 2001, sec. 4.6), drops toward 0 where the surface
// pinches into a crest and below 0 where it folds: whitecaps. Foam is kept
// across frames, decaying exponentially, so breaking crests leave fading
// streaks (as in Atlas: Mihelich & Tcheblokov, "Wakes, Explosions and
// Lighting: Interactive Water Simulation in Atlas", GDC 2019).

import ocean_common;

[[vk::push_constant]] OceanAssembleGpu pc;

StructuredBuffer<float4> g_spectrum;
[format("rgba16f")] RWTexture2DArray<float4> g_displacement;
[format("rgba16f")] RWTexture2DArray<float4> g_derivatives;
[format("rgba16f")] RWTexture2DArray<float4> g_turbulence;

[shader("compute")]
[numthreads(8, 8, 1)]
void compute_main(uint3 tid : SV_DispatchThreadID) {
    uint n = pc.info.x;
    uint c = tid.z;
    if (tid.x >= n || tid.y >= n || c >= pc.info.y) return;
    uint plane = n * n;
    uint idx = tid.y * n + tid.x;
    float4 p0 = g_spectrum[(c * 2u) * plane + idx];      // (h, Dx), (Dz, dh/dx)
    float4 p1 = g_spectrum[(c * 2u + 1u) * plane + idx]; // (dh/dz, dDx/dx), (dDz/dz, dDx/dz)
    float lambda = pc.foam.x;
    int3 at = int3(tid.xy, int(c));
    g_displacement[at] = float4(lambda * p0.y, p0.x, lambda * p0.z, 0.0);
    g_derivatives[at] = float4(p0.w, p1.x, lambda * p1.y, lambda * p1.z);
    float jxx = 1.0 + lambda * p1.y;
    float jzz = 1.0 + lambda * p1.z;
    float jxz = lambda * p1.w;
    float jacobian = jxx * jzz - jxz * jxz;
    float old_foam = pc.foam.w != 0.0 ? 0.0 : g_turbulence[at].x;
    // New foam where the surface pinches: full below the threshold minus
    // 0.25, none above it.
    float fresh = saturate((pc.foam.z - jacobian) * 4.0);
    float foam = max(old_foam * pc.foam.y, fresh);
    g_turbulence[at] = float4(foam, jacobian, p0.w * p0.w, p1.x * p1.x);
}
