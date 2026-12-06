// gbuffer_common.slang — the deferred GBuffer pass, shared by the built-in
// pass shader (gbuffer.slang) and the material-shader driver
// (material_pass_gbuffer.slang, ROADMAP A6).
//
// Rasterises meshes with the standard interleaved vertex layout and writes the
// deferred GBuffer: albedo, octahedral-encoded world normal, packed
// metallic/roughness/occlusion, clearcoat, emitted radiance and velocity. Surface
// attributes come from an IMaterial (lib/material.slang) chosen at compile
// time: gbuffer_fragment<M> is specialised for StandardMaterial by the
// built-in pass and for each authored material by the driver. Draws are
// instanced (R9.1): per-instance model + normal matrices are read through a
// buffer device address (lib/instancing.slang). The velocity target (R11,
// lib/velocity.slang) gets each vertex's motion from the per-instance
// previous model matrix (and, for skinned draws, the previous skinned
// position).
//
// Both programs declare the same parameters (this module), so one pipeline
// layout serves every material.

__exported import material;
__exported import seasonal;
import foliage_wind;
import instancing;
import demote;
import pbr;
import velocity;
import parallax;
import relief_shadow;
__exported import pick;
import shading_model;

// Mirrors engine::renderer::GBufferPushConstants (256 bytes). Everything is
// per pass except instances, motion, has_motion, has_prev_positions /
// prev_positions, wind_draw and pick_base, which the pass pushes per draw:
// a draw reads its records from the list's array or from a GPU-written one
// (R14.4, the biome arena, whose draws have no motion records).
//
// prev_positions lives here rather than in InstanceMotion: MoltenVK's SPIR-V
// -> MSL translator (SPIRV-Cross) folds the index of an OpPtrAccessChain on a
// pointer loaded from an array element into that element's index, so
// `motion[instance].prev_positions[vertex]` became
// `motion[instance + vertex].prev_positions` and the GBuffer pipelines failed
// to compile on Metal (issue #103). Rule: never index a pointer that was
// reached through any [...]; a pointer read straight from the push constants
// has no index to fold into (MslPortability.* checks every cooked shader).
// Fixed upstream in SPIRV-Cross 89a33616 (#2705, "Do not fold OpPtrAccessChain
// into the chain of a loaded pointer", 2026-10-14); the rule can be relaxed
// once the MoltenVK on the macOS runners ships a SPIRV-Cross with that fix.
public struct GBufferPushConstants {
    public float4x4        view_proj;      // this frame, jittered
    public float4x4        prev_view_proj; // last frame, unjittered
    public InstanceData*   instances;      // indexed through the visible list
    public InstanceMotion* motion;         // parallel to instances, valid when has_motion != 0
    // The camera's culled list (R6 / R9.4), indexed by instance_index()
    // (includes firstInstance): the instance index into `instances` / `motion`.
    public VisibleInstance* visible;
    public float2          jitter_ndc;     // this frame's projection jitter
    public uint            has_motion;     // 0: camera-only velocity (no previous poses)
    // Per draw: 1 when prev_positions holds last frame's skinned positions (a
    // flag rather than a null test, which would need shaderInt64).
    public uint            has_prev_positions;
    public float           time;           // material clock, seconds
    // The scene's year phase for seasonal materials (lib/seasonal.slang);
    // negative when the scene has no season.
    public float           season_phase;
    public PrevPosition*   prev_positions; // per draw: one per vertex (skinned draws)
    public uint            frame;          // frame counter: the LOD crossfade dither (R9.4.2)
    // Hashed alpha test seed (lib/alpha_test.slang): < 0 plain cutoff test,
    // >= 0 hashed with this per-frame seed (a temporal resolve is on).
    public float           alpha_hash;     // camera is 16-byte aligned after it
    // xyz = camera position, w = 1; for an orthographic view w = 0 and xyz is
    // the unit direction toward the camera.
    public float4          camera;
    // xyz = unit direction toward the sun, w = 1 when relief self-shadows
    // toward it (parallax occlusion, R28); w = 0: no sun.
    public float4          sun;
    // Foliage wind (R14.2, lib/foliage_wind.slang): the per-instance wind
    // (parallel to `instances`) and the bending draws' records, both valid
    // when some draw bends; per draw, its record or FOLIAGE_WIND_NONE.
    public InstanceWind*    wind;
    public FoliageWindDraw* wind_draws;
    public uint             wind_draw;
    // Per draw: added to the record index to make the pick id (render.pick):
    // 0 for the list's records (the id indexes its owners), past them for a
    // GPU-written array's.
    public uint             pick_base;
}
[[vk::push_constant]] public GBufferPushConstants pc;

// Material parameter block (constant buffer + textures + sampler) in its own
// descriptor set, bound per draw via a descriptor buffer.
public ParameterBlock<PbrMaterial> g_material;

public struct GBufferVsIn {
    public float3 position : POSITION;
    public float3 normal   : NORMAL;
    public float2 uv       : TEXCOORD0;
    public float4 tangent  : TANGENT;   // xyz tangent, w bitangent sign
}

// The varyings every GBuffer and pick program reads.
public struct GBufferVsOut {
    public float4 clip      : SV_Position;
    public float3 world_pos : POSITION0;
    public float3 world_n   : NORMAL;
    public float4 world_t   : TANGENT;
    public float2 uv        : TEXCOORD0;
    public float4 cur_clip  : CUR_CLIP;  // = clip, interpolated as a plain varying
    public float4 prev_clip : PREV_CLIP; // last frame's clip position (unjittered)
    // Bit 0: the instance transform mirrors (det < 0), its winding is
    // reversed. Bits 16..31: its LOD crossfade share (VisibleInstance::fade,
    // R9.4.2) as unorm16, bit 1 its sign. One varying every pipeline reads
    // (a crossfade-only one would go unread by the solid pipelines).
    public nointerpolation uint instance_flags : TEXCOORD1;

    public bool mirrored() { return (instance_flags & 1u) != 0; }
    public float lod_fade() {
        float share = float(instance_flags >> 16) / 65535.0;
        return (instance_flags & 2u) != 0 ? -share : share;
    }
}

// ---- Optional varyings ------------------------------------------------------
//
// A vertex output no fragment reads is a wasted interpolator, and the Vulkan
// validation layer reports it (WARNING-Shader-OutputNotConsumed, #512). So
// the varyings only some fragment variants read are not in GBufferVsOut: a
// program's vertex entry point and its fragment entry points are both written
// against VsOut<X, P>, and X (what the alpha test and the seasonal foliage
// read) and P (what the pick pass reads) are empty structs, which declare no
// varying, unless the variant needs one. The vertex math is shared
// (gbuffer_vertex); the vertex entry points of a variant only name the types.

// What a fragment variant reads beyond GBufferVsOut: the object-space
// position (the hashed alpha test's domain, lib/alpha_test.slang, and
// seasonal foliage's leaf cells, lib/seasonal.slang) and the instance's hash
// (its phase spread and leaf salt).
public interface IVsExtra {
    // Vertex stage: the object-space position and the instance's world origin.
    static This make(float3 object_pos, float3 origin);
    // Fragment stage. A variant reads only what its X declares; the others
    // read as zero (and the variant's ISeasonal / IAlphaMode never uses them).
    float3 object_pos();
    float instance_hash();
}

// No optional varying: opaque materials, and authored materials.
public struct ExtraNone : IVsExtra {
    public static ExtraNone make(float3 object_pos, float3 origin) {
        ExtraNone e;
        return e;
    }
    public float3 object_pos() { return float3(0.0, 0.0, 0.0); }
    public float instance_hash() { return 0.0; }
}

// The alpha-tested (MASK) materials.
public struct ExtraObjectPos : IVsExtra {
    public float3 pos : TEXCOORD2;
    public static ExtraObjectPos make(float3 object_pos, float3 origin) {
        ExtraObjectPos e;
        e.pos = object_pos;
        return e;
    }
    public float3 object_pos() { return pos; }
    public float instance_hash() { return 0.0; }
}

// Seasonal foliage: the alpha test's position and the instance's hash.
public struct ExtraSeasonal : IVsExtra {
    public float3 pos : TEXCOORD2;
    public nointerpolation float hash : TEXCOORD3;
    public static ExtraSeasonal make(float3 object_pos, float3 origin) {
        ExtraSeasonal e;
        e.pos = object_pos;
        e.hash = seasonal_instance_hash(origin);
        return e;
    }
    public float3 object_pos() { return pos; }
    public float instance_hash() { return hash; }
}

// The pick pass's id: the instance's index in the frame's instance array
// (lib/pick.slang). The GBuffer programs do not carry it.
public interface IPickSlot {
    static This make(uint slot);
    uint slot();
}

public struct NoPickSlot : IPickSlot {
    public static NoPickSlot make(uint slot) {
        NoPickSlot p;
        return p;
    }
    public uint slot() { return 0u; }
}

public struct PickSlot : IPickSlot {
    public nointerpolation uint instance_slot : TEXCOORD4;
    public static PickSlot make(uint slot) {
        PickSlot p;
        p.instance_slot = slot;
        return p;
    }
    public uint slot() { return instance_slot; }
}

// A program's vertex output and fragment input.
public struct VsOut<X : IVsExtra, P : IPickSlot> {
    public GBufferVsOut base;
    public X extra;
    public P pick;
}

public struct GBufferOut {
    public float4 albedo    : SV_Target0;   // rgb albedo, a relief depth code (relief_shadow.slang)
    public float2 normal    : SV_Target1;   // oct-encoded world normal
    public float4 material  : SV_Target2;   // r metallic, g roughness, b occlusion
    public float4 clearcoat : SV_Target3;   // the shading model and its data (lib/shading_model.slang)
    public float4 emissive  : SV_Target4;   // rgb emitted radiance (linear HDR), a diffuse transmission
    public float2 velocity  : SV_Target5;   // uv motion (lib/velocity.slang)
}

// The shared vertex math's result: the varyings every program reads, and what
// the optional ones are made from (the instance's index in the frame's
// instance array and its world origin).
public struct GBufferVertex {
    public GBufferVsOut base;
    public uint         slot;
    public float3       origin;
}

// The vertex math every GBuffer and pick program shares.
public GBufferVertex gbuffer_vertex_base(GBufferVsIn input) {
    const VisibleInstance visible = pc.visible[instance_index()];
    const uint instance = visible.index;
    InstanceData inst = pc.instances[instance];
    GBufferVertex v;
    GBufferVsOut o;
    float4 world = inst.world_position(input.position);

    float4x4 prev_model = inst.model;
    float3 prev_position = input.position;
    if (pc.has_motion != 0) {
        prev_model = pc.motion[instance].prev_model;
        if (pc.has_prev_positions != 0) prev_position = pc.prev_positions[vertex_index()].position.xyz;
    }
    float4 prev_world = mul(prev_model, float4(prev_position, 1.0));
    // Foliage wind (R14.2): this frame's bend, and last frame's for the
    // velocity (its model, wind and time), as the shadow casters bend it.
    if (pc.wind_draw != FOLIAGE_WIND_NONE) {
        const FoliageWindDraw draw = pc.wind_draws[pc.wind_draw];
        const InstanceWind wind = pc.wind[instance];
        world = float4(foliage_wind_position(draw, inst.model, input.position, wind.current), 1.0);
        prev_world = float4(foliage_wind_position(draw, prev_model, prev_position, wind.previous),
                            1.0);
    }
    o.clip = mul(pc.view_proj, world);
    o.world_pos = world.xyz;
    o.cur_clip = o.clip;
    o.prev_clip = mul(pc.prev_view_proj, prev_world);

    // Cofactor normal matrix (non-uniform scale) + mirrored tangent handedness.
    o.world_n = normalize(inst.world_normal(input.normal));
    float4 t = inst.world_tangent(input.tangent);
    o.world_t = float4(normalize(t.xyz), t.w);
    o.uv = input.uv;
    // sign(det M), see InstanceData; the fade as unorm16 plus its sign bit.
    o.instance_flags = (inst.normal_c0.w < 0.0 ? 1u : 0u) |
                       ((asuint(visible.fade) >> 31) << 1) |
                       (uint(round(saturate(abs(visible.fade)) * 65535.0)) << 16);
    v.base = o;
    v.slot = instance + pc.pick_base;
    v.origin = inst.world_position(float3(0.0, 0.0, 0.0)).xyz;
    return v;
}

// The vertex stage of a variant: the shared math plus the varyings X and P
// declare.
public VsOut<X, P> gbuffer_vertex<X : IVsExtra, P : IPickSlot>(GBufferVsIn input) {
    const GBufferVertex v = gbuffer_vertex_base(input);
    VsOut<X, P> o;
    o.base = v.base;
    o.extra = X::make(input.position, v.origin);
    o.pick = P::make(v.slot);
    return o;
}

// LOD crossfade (R9.4.2, engine/renderer/instance_lod.hpp): an instance
// blending between two levels is drawn at both, each keeping the pixels its
// complementary dither selects. Solid draws use LodSolid (no test: their
// SPIR-V keeps early depth testing); the fading draws, LodDithered.
public interface ILodFade {
    // Discards the fragment the crossfade hides. Fragment stage only.
    static void test(GBufferVsOut input);
}

public struct LodSolid : ILodFade {
    public static void test(GBufferVsOut input) {}
}

public struct LodDithered : ILodFade {
    public static void test(GBufferVsOut input) {
        // SV_Position holds the pixel centre in the fragment stage.
        if (!lod_dither_keep(input.lod_fade(), lod_dither_noise(floor(input.clip.xy), pc.frame))) {
            demote_fragment();
        }
    }
}

// Component-wise sign that maps zero to +1 (octahedral encoding convention).
float2 sign_nonzero(float2 v) {
    return float2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0);
}

// Octahedral encode a unit vector into [-1, 1]^2 (stored in an RG16F target).
public float2 oct_encode(float3 n) {
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    float2 e = n.xy;
    if (n.z < 0.0) {
        e = (1.0 - abs(float2(e.y, e.x))) * sign_nonzero(e);
    }
    return e;
}

// Shading point -> MaterialInput: interpolants, the push-constant clock and
// camera, the bound material's constants and its built-in PBR evaluation.
public MaterialInput gbuffer_material_input(GBufferVsOut input) {
    MaterialInput m;
    m.uv = input.uv;
    m.world_pos = input.world_pos;
    m.normal = normalize(input.world_n);
    m.view_dir = pc.camera.w != 0.0 ? normalize(pc.camera.xyz - input.world_pos)
                                    : normalize(pc.camera.xyz);
    m.time = pc.time;
    m.params = g_material.params;
    m.standard = g_material.evaluate(input.uv);
    return m;
}

// The seasonal inputs at this fragment.
public SeasonInput gbuffer_season_input<X : IVsExtra, P : IPickSlot>(VsOut<X, P> input) {
    SeasonInput s;
    s.phase = pc.season_phase;
    s.object_pos = input.extra.object_pos();
    s.instance_hash = input.extra.instance_hash();
    return s;
}

// Evaluates material M at this fragment.
public SurfaceSample gbuffer_evaluate<M : IMaterial>(GBufferVsOut input) {
    return M::evaluate(gbuffer_material_input(input));
}

// ---- Relief (parallax occlusion mapping, R28) --------------------------------

// What the relief variant changes at a fragment: the displaced uv the
// material is read at, the displaced point (world offset from the polygon,
// along the view ray), and the self-shadow toward the sun.
public struct GBufferRelief {
    public float2 uv;
    public float3 offset;    // world-space, displaced point minus the polygon point
    public float  shadow;    // 1 lit .. 0 (the sun only)
    public float  depth_m;   // the relief's full depth in metres (0: none)
    public float2 ddx_uv;    // the undisplaced pixel's uv derivatives
    public float2 ddy_uv;
}

// The shading normal's side: glTF doubleSided back faces are lit with the
// reversed normal (gbuffer_pack).
public float3 gbuffer_side_normal(GBufferVsOut input, bool front_face) {
    const bool outside = front_face != input.mirrored();
    float3 n = normalize(input.world_n);
    if (!outside && (g_material.params.flags & MATERIAL_DOUBLE_SIDED) != 0) n = -n;
    return n;
}

// A relief mode (the parallax march; future: other height-field surfaces):
// march() takes its fragment derivatives first, in uniform control flow;
// evaluate() reads the material at the displaced uv.
public interface IRelief {
    static GBufferRelief march(GBufferVsOut input, bool front_face);
    static SurfaceSample evaluate(GBufferVsOut input, GBufferRelief relief);
}

// The material's height map, marched along the view ray (lib/parallax.slang).
public struct ParallaxOcclusion : IRelief {
    public static GBufferRelief march(GBufferVsOut input, bool front_face) {
        GBufferRelief r;
        r.ddx_uv = ddx(input.uv);
        r.ddy_uv = ddy(input.uv);
        const float3 dpdx = ddx(input.world_pos);
        const float3 dpdy = ddy(input.world_pos);
        r.uv = input.uv;
        r.offset = float3(0.0, 0.0, 0.0);
        r.shadow = 1.0;
        r.depth_m = 0.0;
        const PbrMaterialParams mp = g_material.params;
        const float3 n = gbuffer_side_normal(input, front_face);
        const ParallaxFrame frame = parallax_frame(dpdx, dpdy, r.ddx_uv, r.ddy_uv, n);
        ParallaxParams p;
        p.uv = input.uv;
        p.scale = mp.parallax.x;
        p.reference = mp.parallax.y;
        p.fade_with_lod = true;
        const float4 m = mp.uv_mat[MATERIAL_SLOT_NORMAL];
        const float4 packed = mp.uv_offset[MATERIAL_SLOT_NORMAL >> 1];
        const float2 offset = (MATERIAL_SLOT_NORMAL & 1u) == 0u ? packed.xy : packed.zw;
        const TextureHeightField field =
            texture_height_field(g_material.height_tex, g_material.samp, m, offset, r.ddx_uv,
                                 r.ddy_uv, p.texels_per_uv, p.lod);
        const float3 to_eye = pc.camera.w != 0.0 ? normalize(pc.camera.xyz - input.world_pos)
                                                 : normalize(pc.camera.xyz);
        const ParallaxHit hit = parallax_march(field, frame, to_eye, p);
        r.uv = hit.uv;
        r.offset = -to_eye * hit.travel;
        if (pc.sun.w > 0.0) r.shadow = parallax_self_shadow(field, frame, hit, pc.sun.xyz, p);
        // hit.scale is 0 where the relief has faded out with the mip level.
        if (frame.valid) r.depth_m = hit.scale * frame.world_per_uv;
        return r;
    }
    public static SurfaceSample evaluate(GBufferVsOut input, GBufferRelief relief) {
        GradientLookup lookup;
        lookup.ddx_uv = relief.ddx_uv;
        lookup.ddy_uv = relief.ddy_uv;
        return g_material.evaluate_with(relief.uv, lookup);
    }
}

// The GBuffer targets plus the displaced depth: conservative (never in
// front of the polygon), so the pipeline keeps its early depth test.
public struct GBufferReliefOut {
    public float4 albedo    : SV_Target0;
    public float2 normal    : SV_Target1;
    public float4 material  : SV_Target2;
    public float4 clearcoat : SV_Target3;
    public float4 emissive  : SV_Target4;
    public float2 velocity  : SV_Target5;
    public float  depth     : SV_DepthGreaterEqual;
}

// The relief's GBuffer output: the displaced point's depth and velocity (its
// offset rides on both frames' clip positions; for a moving instance the
// offset is taken as rigidly translated, exact for static and translating
// surfaces), and the self-shadow in the material target's alpha. The alpha
// stays the coverage mask (>= 0.5 on geometry): the shadow sits on the 8-bit
// codes 128..255 (lib/relief_shadow.slang), which lighting.slang decodes; 1
// (no relief shadow) everywhere else. The albedo's alpha carries the
// relief's depth (relief_depth_encode), which lighting weighs against the
// cascade's resolution to fade the self-shadow where the cascade draws the
// relief itself.
public GBufferReliefOut gbuffer_relief_output(GBufferVsOut input, GBufferRelief relief,
                                              GBufferOut g) {
    GBufferReliefOut o;
    o.albedo = float4(g.albedo.rgb, relief_depth_encode(relief.depth_m));
    o.normal = g.normal;
    o.material = float4(g.material.rgb, relief_shadow_encode(relief.shadow));
    o.clearcoat = g.clearcoat;
    o.emissive = g.emissive;
    const float4 cur = input.cur_clip + mul(pc.view_proj, float4(relief.offset, 0.0));
    const float4 prev = input.prev_clip + mul(pc.prev_view_proj, float4(relief.offset, 0.0));
    o.velocity = surface_velocity(cur, prev, pc.jitter_ndc);
    // SV_Position.z is the polygon's depth at this pixel.
    o.depth = max(cur.z / max(cur.w, 1e-6), input.clip.z);
    return o;
}

// The pick targets (lib/pick.slang) of this fragment: the instance and the
// world normal as the GBuffer shades it before normal mapping, reversed on
// the back of a double-sided surface. `front_face` is SV_IsFrontFace.
public PickOut gbuffer_pick<X : IVsExtra>(VsOut<X, PickSlot> input, bool front_face) {
    PickOut o;
    o.id = input.pick.slot() + 1u;
    o.normal = float4(gbuffer_side_normal(input.base, front_face), input.base.cur_clip.w);
    return o;
}

// Packs surface attributes into the GBuffer targets. `front_face` is
// SV_IsFrontFace.
public GBufferOut gbuffer_pack(GBufferVsOut input, SurfaceSample s, bool front_face) {
    // Build the world-space normal from the tangent-space material normal.
    // glTF doubleSided: the back face is lit with the reversed normal (the
    // tangent frame flips with it, keeping the normal map's handedness).
    // SV_IsFrontFace follows screen winding; a mirrored instance's outside
    // faces wind clockwise, so they arrive as back faces.
    bool outside = front_face != input.mirrored();
    float3 n = normalize(input.world_n);
    if (!outside && (g_material.params.flags & MATERIAL_DOUBLE_SIDED) != 0) {
        n = -n;
    }
    float3 t = normalize(input.world_t.xyz - n * dot(n, input.world_t.xyz));
    float3 b = cross(n, t) * input.world_t.w;
    float3 world_n = normalize(t * s.normal_ts.x + b * s.normal_ts.y + n * s.normal_ts.z);

    // Specular AA at GBuffer-write time (the deferred lighting pass is compute
    // and has no derivatives): fold sub-pixel normal variance into roughness.
    float roughness = pbr_specular_aa(world_n, saturate(s.roughness));
    float coat_roughness = pbr_specular_aa(world_n, saturate(s.clearcoat_roughness));

    GBufferOut o;
    // Alpha: the relief depth code (lib/relief_shadow.slang), 1.0 = no
    // relief; gbuffer_relief_output writes the relief's. A material flagged
    // MATERIAL_NO_DECALS sets the shading-model byte's no-decals bit
    // (R24.3, lib/shading_model.slang).
    const bool no_decals = (g_material.params.flags & MATERIAL_NO_DECALS) != 0;
    o.albedo    = float4(saturate(s.albedo), 1.0);
    o.normal    = oct_encode(world_n);
    o.material  = float4(saturate(s.metallic), roughness, saturate(s.occlusion), 1.0);
    o.clearcoat = shading_standard(s.clearcoat, coat_roughness, no_decals);
    // R14.2: foliage materials shade with the two-sided foliage model, its
    // back-lighting lobe and canopy extinction in place of the coat
    // (lib/shading_model.slang).
    if ((g_material.params.flags & MATERIAL_FOLIAGE) != 0) {
        o.clearcoat = shading_foliage(g_material.params.foliage.x, g_material.params.foliage.y,
                                      g_material.params.foliage_canopy.x, no_decals);
    }
    o.emissive  = float4(max(s.emissive, float3(0.0)), saturate(s.transmission));
    o.velocity  = surface_velocity(input.cur_clip, input.prev_clip, pc.jitter_ndc);
    return o;
}
