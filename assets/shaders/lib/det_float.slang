// det_float.slang — deterministic single-precision functions, bit for bit the
// CPU's src/terrain/det_float.cpp (operation for operation: change both
// together; the header there explains why and cites the sources). Built from
// + - *, floor, comparisons and bit casts only, so a kernel loaded with
// ShaderLoadOptions::strict_float (no contraction) gets the CPU's bits on any
// driver, where the built-in sin / cos / pow / sqrt and division differ (#392).

static const float k_min_normal = 1.17549435e-38; // FLT_MIN

// ln x for a positive normal x (Cephes logf.c).
float det_log_normal(float x) {
    uint bits = asuint(x);
    int e = int((bits >> 23u) & 0xffu) - 126;
    float m = asfloat((bits & 0x007fffffu) | 0x3f000000u); // [0.5, 1)
    if (m < 0.707106769) {
        e -= 1;
        m = m + m - 1.0;
    } else {
        m = m - 1.0;
    }
    float z = m * m;
    float y = ((((((((0.0703768358 * m - 0.115146101) * m + 0.116769984) * m - 0.12420141) * m +
                   0.142493233) * m - 0.166680574) * m + 0.200007141) * m - 0.24999994) * m +
               0.333333313) * m * z;
    float fe = float(e);
    y = y + -0.000212194442 * fe;
    y = y + -0.5 * z;
    float r = m + y;
    r = r + 0.693359375 * fe;
    return r;
}

// e^y for y <= 0 (Cephes expf.c); 0 below -87 (no subnormal results).
float det_exp_nonpositive(float y) {
    if (y < -87.0) return 0.0;
    float z = floor(1.44269502 * y + 0.5);
    float x = y - z * 0.693359375;
    x = x - z * -0.000212194442;
    int n = int(z);
    float xx = x * x;
    float p = (((((0.000198756912 * x + 0.00139819994) * x + 0.00833345205) * x + 0.0416657962) *
                    x + 0.166666657) * x + 0.5) * xx + x + 1.0;
    return p * asfloat(uint(n + 127) << 23u);
}

// sin(x) and cos(x) for |x| below about 1e4.
public void det_sincos(float x, out float s, out float c) {
    if (abs(x) < k_min_normal) x = 0.0;
    float j = floor(x * 0.636619747 + 0.5);
    float r = ((x - j * 1.5703125) - j * 0.000483751297) - j * 7.54979013e-08;
    float z = r * r;
    float sr = ((-0.000195152956 * z + 0.00833216123) * z - 0.166666552) * z * r + r;
    float cr = ((2.44331568e-05 * z - 0.00138873165) * z + 0.0416666456) * z * z - 0.5 * z + 1.0;
    int q = int(j) & 3;
    if (q == 0) {
        s = sr;
        c = cr;
    } else if (q == 1) {
        s = cr;
        c = -sr;
    } else if (q == 2) {
        s = -sr;
        c = -cr;
    } else {
        s = -cr;
        c = sr;
    }
}

// x^e for x in [0, 1] and e >= 0 (0 stays 0).
public float det_pow01(float x, float e) {
    if (!(x >= k_min_normal)) return 0.0;
    float y = e * det_log_normal(x);
    return det_exp_nonpositive(y);
}

// det_pow01(x, e) and det_pow01(x, e - 1) for e >= 1, sharing ln x: the same
// bits as the two calls (det_float.cpp pow01_pair).
public void det_pow01_pair(float x, float e, out float x_e, out float x_e1) {
    if (!(x >= k_min_normal)) {
        x_e = 0.0;
        x_e1 = 0.0;
        return;
    }
    float ln_x = det_log_normal(x);
    x_e = det_exp_nonpositive(e * ln_x);
    x_e1 = det_exp_nonpositive((e - 1.0) * ln_x);
}

// 1 / x for a positive normal x.
public float det_rcp(float x) {
    float y = asfloat(0x7ef311c3u - asuint(x));
    y = y * (2.0 - x * y);
    y = y * (2.0 - x * y);
    y = y * (2.0 - x * y);
    y = y * (2.0 - x * y);
    return y;
}

// 1 / sqrt(x) for a positive normal x.
public float det_rsqrt(float x) {
    float h = 0.5 * x;
    float y = asfloat(0x5f375a86u - (asuint(x) >> 1u));
    y = y * (1.5 - h * y * y);
    y = y * (1.5 - h * y * y);
    y = y * (1.5 - h * y * y);
    return y;
}

// smoothstep(e0, e1, x) with the division as det_rcp (e1 > e0).
public float det_smoothstep(float e0, float e1, float x) {
    float t = clamp((x - e0) * det_rcp(e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
