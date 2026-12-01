// octahedral.slang — the GBuffer's octahedral world normal (RG16F): decoding,
// and encoding for passes that rewrite it (R14.1: weather_gbuffer.slang).
// gbuffer_common.slang encodes it the same way.

public float3 oct_decode(float2 e) {
    float3 n = float3(e.x, e.y, 1.0 - abs(e.x) - abs(e.y));
    float t = max(-n.z, 0.0);
    n.x += n.x >= 0.0 ? -t : t;
    n.y += n.y >= 0.0 ? -t : t;
    return normalize(n);
}

// Component-wise sign that maps zero to +1 (octahedral encoding convention).
float2 oct_sign_nonzero(float2 v) {
    return float2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0);
}

// Octahedral encode a unit vector into [-1, 1]^2 (as gbuffer_common.slang).
public float2 oct_encode(float3 n) {
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    float2 e = n.xy;
    if (n.z < 0.0) {
        e = (1.0 - abs(float2(e.y, e.x))) * oct_sign_nonzero(e);
    }
    return e;
}
