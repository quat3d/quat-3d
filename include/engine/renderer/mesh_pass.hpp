#pragma once

// MeshPass — deferred GBuffer pass (Phase 3, Slice 3.5).
//
// Rasterises instanced (mesh, material) draws into the GBuffer (albedo,
// octahedral world normal, packed metallic/roughness/occlusion, clearcoat,
// emission, velocity, depth) using gbuffer.slang. Materials are bound through
// a descriptor buffer per distinct material (the PbrMaterial parameter block
// from Slice 3.4); per-instance transforms come from the pass's instance
// buffer (R9.1, draw_batching.hpp) and their previous-frame poses from a
// parallel motion buffer (R11, velocity.hpp). The lighting pass (3.6)
// consumes the GBuffer this pass produces.
//
// Pipelines are keyed by GBufferVariant: the material's shader module and its
// alpha mode. glTF MASK materials (asset::material_alpha_mask) use the
// alpha-tested fragment entry point of the built-in program (gbuffer.slang
// fragment_masked, R12.11) and draw after every opaque variant; opaque
// pipelines have no discard and keep early depth testing. A material whose
// `shader` names an authored material shader (ROADMAP A6) draws with that
// shader's program (cooked/shaders/materials/<name>.gbuffer.spv, same
// pipeline layout; it cuts out below alpha 0.5 itself, so it draws with the
// alpha-tested group); until it is compiled the built-in program draws it.

#include <array>
#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/asset/texture_asset.hpp"
#include "engine/core/error.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/foliage_wind_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/instance_cull_pass.hpp"
#include "engine/renderer/instance_lod_history.hpp"
#include "engine/renderer/lod_settings.hpp"
#include "engine/renderer/material_pipelines.hpp"
#include "engine/renderer/pick_pass.hpp"
#include "engine/renderer/velocity.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/managed_pipeline.hpp"
#include "engine/rhi/push_constants.hpp"
#include "engine/rhi/render_graph.hpp"

namespace engine::rhi {
class Device;
class GpuAllocator;
class PipelineCache;
struct LoadedShader;
}

namespace engine::renderer {

// GBuffer attachment formats. Albedo/material are 8-bit UNORM; the world normal
// is octahedral-encoded into an RG16F target; emitted radiance is linear HDR
// (RGBA16F, a core colour-attachment format); depth is 32-bit float.
//
// Channels with an engine meaning beyond their name (assets/shaders/lib/
// relief_shadow.slang has the codecs; keep them UNORM, never sRGB):
//   - albedo.a: the parallax relief's world depth (#459), read by lighting to
//     fade the relief self-shadow where the cascades resolve the relief.
//     Code 255 = no relief (every non-relief writer stores 1.0); codes
//     128..254 = 1 mm .. 1 m on a log scale. Passes that modify the albedo
//     after the GBuffer (grass ground, weather, decals) change rgb only and
//     write alpha back unchanged.
//   - material.a: coverage (0 = background, >= 0.5 = geometry) carrying the
//     relief self-shadow on codes 128..255 (R28).
//   - clearcoat (RGBA8, the shading-model target; lib/shading_model.slang):
//     a = a byte of bit fields (shading_alpha_encode / shading_code_decode,
//     read back exactly): bits 0..1 the shading model (R14.2: 0 standard,
//     1 foliage), bit 2 no-decals (R24.3). standard: rg = coat strength and
//     roughness; foliage: rg = forward scatter and wrap, b = sqrt(canopy
//     extinction / 10).
//     Writers: gbuffer_pack (mesh pass; relief output passes it through),
//     terrain.slang (0: standard, receives decals), grass.slang (foliage).
//     Readers: lighting.slang (model, coat, foliage lobe), decal_apply.slang
//     (no-decals bit). Encode / decode only through lib/shading_model.slang.
inline constexpr VkFormat gbuffer_albedo_format    = VK_FORMAT_R8G8B8A8_UNORM;
inline constexpr VkFormat gbuffer_normal_format    = VK_FORMAT_R16G16_SFLOAT;
inline constexpr VkFormat gbuffer_material_format  = VK_FORMAT_R8G8B8A8_UNORM;
// The shading-model target (lib/shading_model.slang): rg clearcoat or the
// foliage lobe, b foliage canopy extinction, a shading model (R14.2).
inline constexpr VkFormat gbuffer_clearcoat_format = VK_FORMAT_R8G8B8A8_UNORM;
// The target's alpha byte (R24.3); mirror SHADING_MODEL_MASK / SHADING_NO_DECALS
// in lib/shading_model.slang.
inline constexpr std::uint8_t gbuffer_shading_model_mask = 3;
inline constexpr std::uint8_t gbuffer_shading_no_decals = 4;
inline constexpr VkFormat gbuffer_emissive_format  = VK_FORMAT_R16G16B16A16_SFLOAT;
inline constexpr VkFormat gbuffer_depth_format     = VK_FORMAT_D32_SFLOAT;

// Upper bound on the mips material samplers may reach (covers 32k textures);
// shared by the GBuffer and transparent passes.
inline constexpr std::uint32_t material_sampler_max_lod = 16;

// Colour attachments of every GBuffer writer, in SV_Target order.
inline constexpr std::array<VkFormat, 6> gbuffer_color_formats{
    gbuffer_albedo_format,    gbuffer_normal_format,   gbuffer_material_format,
    gbuffer_clearcoat_format, gbuffer_emissive_format, velocity_format};

// Resource handles for the GBuffer targets within a compiled RenderGraph frame,
// plus the view motion every writer of these targets computes velocity with
// (terrain and grass draw into them after the mesh pass).
struct GBufferTargets {
    rhi::ResourceHandle albedo;
    rhi::ResourceHandle normal;
    rhi::ResourceHandle material;
    // The shading-model target (RGBA8, lib/shading_model.slang): a = model;
    // standard rg = coat strength and roughness; foliage rg = scatter and
    // wrap, b = sqrt(canopy extinction / 10).
    rhi::ResourceHandle clearcoat;
    rhi::ResourceHandle emissive;  // rgb = emitted radiance (added by lighting)
    rhi::ResourceHandle velocity;  // velocity_format, velocity.hpp convention
    rhi::ResourceHandle depth;
    ViewMotion          motion{};
};

// How a material is drawn into the GBuffer. `module` names its material
// shader module (empty = the built-in gbuffer.slang program; an authored
// material shader, ROADMAP A6, otherwise); `alpha` picks the opaque, the
// alpha-tested (glTF MASK) or the seasonal-foliage (alpha test + leaf drop and
// colour ramp, R25.2) entry point of the built-in program. The two cut-out
// modes draw after the opaque one. `dithered` picks its LOD-crossfade twin
// (R9.4.2), which draws the instances blending between two levels.
// `parallax` picks the relief twin (parallax occlusion, R28) of the built-in
// opaque and alpha-tested entry points: materials with a loaded height map
// and a height scale > 0 (asset::material_draws_relief). Its pipelines are
// built when the first such material is seen (MeshPass::prewarm_relief), so
// scenes without relief never build them.
enum class GBufferAlphaMode : std::uint8_t { opaque, masked, seasonal };
struct GBufferVariant {
    std::string      module;
    GBufferAlphaMode alpha = GBufferAlphaMode::opaque;
    bool             dithered = false;
    bool             parallax = false;

    [[nodiscard]] auto operator<=>(const GBufferVariant&) const = default;
};
[[nodiscard]] GBufferVariant gbuffer_variant(const asset::MaterialAsset& material);

// Push-constant block, mirrors GBufferPushConstants in lib/gbuffer_common.slang
// (256 bytes): the jittered view-projection, last frame's unjittered one, the
// device addresses of the InstanceData and InstanceMotion arrays, this frame's
// jitter, the material clock and the camera (materials' view direction), all
// per pass; and, per draw, the address of last frame's skinned positions
// (InstancedDraw::prev_positions; `has_prev_positions` mirrors it != 0, a null
// test in the shader would need shaderInt64).
struct GBufferPushConstants {
    glm::mat4       view_proj{1.0F};
    glm::mat4       prev_view_proj{1.0F};
    VkDeviceAddress instances = 0;
    VkDeviceAddress motion = 0;
    VkDeviceAddress visible = 0; // the camera's culled list (InstanceCuller)
    glm::vec2       jitter_ndc{0.0F};
    std::uint32_t   has_motion = 0;
    std::uint32_t   has_prev_positions = 0; // per draw
    float           time = 0.0F; // material clock, seconds
    float           season_phase = -1.0F; // year phase (seasonal materials); < 0: no season
    VkDeviceAddress prev_positions = 0; // per draw
    std::uint32_t   frame = 0;   // frame counter: the LOD crossfade dither (R9.4.2)
    // Hashed alpha test (lib/alpha_test.slang, R26.3): < 0 plain cutoff,
    // >= 0 hashed with this per-frame seed.
    float           alpha_hash = -1.0F; // camera is 16-byte aligned after it
    // xyz = camera position, w = 1; orthographic: xyz = unit direction toward
    // the camera, w = 0.
    glm::vec4       camera{0.0F, 0.0F, 0.0F, 1.0F};
    // xyz = unit direction toward the sun, w = 1 when relief self-shadows
    // toward it (R28); w = 0: no sun.
    glm::vec4       sun{0.0F, 1.0F, 0.0F, 0.0F};
    // Foliage wind (R14.2, FoliageWindBinding): per pass the InstanceWind
    // and FoliageWindDraw arrays, per draw its record (foliage_wind_none:
    // the draw does not bend).
    VkDeviceAddress wind = 0;
    VkDeviceAddress wind_draws = 0;
    std::uint32_t   wind_draw = 0xFFFFFFFFU;
    // Per draw (render.pick): added to the record index to make the pick id;
    // 0 for the list's instances, the list's instance count for GPU-sourced
    // draws (R14.4), so their ids follow the owners'.
    std::uint32_t   pick_base = 0;
    std::uint32_t   pad_wind[2]{};
};
static_assert(sizeof(GBufferPushConstants) <= rhi::required_push_constant_bytes,
              "over the push-constant budget (engine/rhi/push_constants.hpp)");
static_assert(sizeof(GBufferPushConstants) == 256, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, wind) == 224, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, wind_draw) == 240, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, pick_base) == 244, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, instances) == 128, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, visible) == 144, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, has_prev_positions) == 164,
              "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, time) == 168, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, alpha_hash) == 188, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, season_phase) == 172,
              "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, prev_positions) == 176,
              "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, frame) == 184, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, camera) == 192, "must match gbuffer_common.slang");
static_assert(offsetof(GBufferPushConstants, sun) == 208, "must match gbuffer_common.slang");

class MeshPass {
public:
    [[nodiscard]] static std::expected<MeshPass, core::Error>
    create(const rhi::Device& device, rhi::GpuAllocator& allocator,
           rhi::PipelineCache& cache, const rhi::TransferContext& transfer,
           const std::string& cooked_shader_dir,
           std::shared_ptr<InstanceLodHistory> lod_history = nullptr);

    MeshPass() = default;
    MeshPass(MeshPass&&) noexcept = default;
    MeshPass& operator=(MeshPass&&) noexcept = default;
    MeshPass(const MeshPass&) = delete;
    MeshPass& operator=(const MeshPass&) = delete;

    // Declare the GBuffer transient targets and the gbuffer pass into `graph`,
    // drawing each InstancedDraw of `list` with one instanced draw per submesh.
    // Uploads `list.instances` into the pass's instance buffer and builds one
    // descriptor buffer per distinct material. Those (and the per-frame draw
    // record) are owned by the pass and live until the next call, so `graph`
    // must be compiled + executed before add_to_graph is called again.
    //
    // `view_proj` is what rasterisation uses (jittered in the frame loop);
    // `motion` turns positions into the velocity target (velocity.hpp).
    [[nodiscard]] std::expected<GBufferTargets, core::Error>
    add_to_graph(rhi::RenderGraph& graph, VkExtent2D extent, const glm::mat4& view_proj,
                 const InstancedDrawList& list, const ViewMotion& motion);

    // Without camera motion or jitter (ViewMotion::still(view_proj)).
    [[nodiscard]] std::expected<GBufferTargets, core::Error>
    add_to_graph(rhi::RenderGraph& graph, VkExtent2D extent, const glm::mat4& view_proj,
                 const InstancedDrawList& list);

    // Convenience: batches `draws` with batch_draws() and draws the result.
    [[nodiscard]] std::expected<GBufferTargets, core::Error>
    add_to_graph(rhi::RenderGraph& graph, VkExtent2D extent, const glm::mat4& view_proj,
                 std::span<const DrawItem> draws);

    // Texture LOD bias for material sampling (texture_lod_bias(): negative
    // when rendering below display resolution). Recreates the material
    // sampler when it changes; call between frames of this pass's slot.
    [[nodiscard]] std::expected<void, core::Error> set_texture_lod_bias(float bias);

    // Instance levels of detail (R9.4.2, instance_lod.hpp): the settings and
    // the history slots the instance records' keys use (LodSlots::capacity();
    // 0 = no hysteresis or crossfade) and the app's frame number, which
    // steps the crossfade dither (one sequence across the frame slots, so
    // consecutive frames never repeat a mask). The history is the one given
    // to create() (shared by the frame slots), if any.
    void set_lod(const LodSettings& settings, std::uint32_t slots, std::uint32_t frame) {
        lod_settings_ = settings;
        lod_slots_ = slots;
        dither_frame_ = frame;
    }

    // The material clock (MaterialInput::time): seconds since the pass was
    // created, or a fixed value (deterministic captures, tests); nullopt
    // returns to the running clock.
    void set_material_time(std::optional<float> seconds) { fixed_time_ = seconds; }

    // Hashed alpha testing of MASK materials (R26.3): on when a temporal
    // resolve integrates the dither (TAA), seeded per frame by `frame`; off
    // is the plain alpha cutoff.
    void set_alpha_hash(bool hashed, std::uint64_t frame) {
        alpha_hash_ = hashed ? static_cast<float>(frame % 64U) : -1.0F;
    }
    // The scene's year phase for seasonal materials (R25.2); nullopt when the
    // scene has no season: seasonal materials then draw their base colour in
    // full foliage.
    void set_season_phase(std::optional<float> phase) { season_phase_ = phase; }
    // The sun relief self-shadows toward (parallax occlusion, R28): the unit
    // direction toward it, or nullopt (no sun: no relief self-shadow).
    void set_sun(std::optional<glm::vec3> to_sun) { sun_ = to_sun; }
    // Whether relief materials draw their relief (render setting
    // parallax.enabled, R28); off: they draw flat, on the plain pipelines.
    void set_relief(bool enabled) { relief_ = enabled; }
    // Builds the relief twins of the built-in opaque and alpha-tested
    // pipelines (plain and LOD-crossfade: four). add_to_graph calls it on the
    // first material asking for relief (asset::material_asks_for_relief), so
    // they exist before its height map arrives; callers that know a scene
    // holds relief may call it at load. Idempotent.
    [[nodiscard]] std::expected<void, core::Error> prewarm_relief();
    [[nodiscard]] bool relief_pipelines_ready() const { return relief_ready_; }
    // This frame's wind for the draws that bend (R14.2, foliage_wind_pass.hpp);
    // the default (disabled) leaves every draw still.
    void set_foliage_wind(const FoliageWindInput& wind) { wind_input_ = wind; }
    [[nodiscard]] float material_time() const;

    // The pick pass (render.pick, pick_pass.hpp): redraws this frame's opaque
    // draws (the last add_to_graph's: its culled instances, levels of detail
    // and alpha tests) into `targets`, loading what they hold, through
    // `pick_vp` (pick_view_proj of the unjittered camera). Ids are the
    // instances' indices in that call's list + 1. Call after add_to_graph,
    // in the same graph. The pick pipelines are created on the first call
    // (frames and players that never pick do not pay for them); fails when
    // they cannot be.
    // Creates the pick pipelines if they are not yet (add_pick_to_graph does
    // too): call before declaring a pick's targets, so a failure leaves the
    // graph untouched.
    [[nodiscard]] std::expected<void, core::Error> prepare_pick();
    [[nodiscard]] std::expected<void, core::Error> add_pick_to_graph(rhi::RenderGraph& graph,
                                                                     const PickTargets& targets,
                                                                     const glm::mat4& pick_vp);

    // This frame's camera cull (tests and tools read its outputs back).
    [[nodiscard]] const InstanceCuller& culler() const { return culler_; }

    // Pipelines of authored material shaders (ROADMAP A6).
    [[nodiscard]] const MaterialPipelines& material_pipelines() const { return materials_; }

private:
    struct FrameDraw {
        VkBuffer                 vertex_buffer = VK_NULL_HANDLE;
        VkBuffer                 index_buffer  = VK_NULL_HANDLE;
        std::span<const asset::SubMesh> submeshes{};
        VkDeviceAddress          prev_positions = 0; // per-draw push constant
        std::uint32_t            wind_draw = foliage_wind_none; // per-draw push constant
        // Per-draw push constants: the records' array (the list's, or a
        // GPU-written one, R14.4), its motion records and the pick id base.
        VkDeviceAddress          instances = 0;
        VkDeviceAddress          motion = 0;
        std::uint32_t            has_motion = 0;
        std::uint32_t            pick_base = 0;
        // Per-draw push constants: the wind arrays `wind_draw` indexes (the
        // pass's FoliageWindPass, or the list's GPU wind, R14.4).
        VkDeviceAddress          wind = 0;
        VkDeviceAddress          wind_draws = 0;
        std::uint32_t            first_instance = 0;
        std::uint32_t            instance_count = 0;
        std::uint32_t            descriptor_index = 0;
        std::uint32_t            draw = 0; // index in the draw list (culler)
        const rhi::ManagedPipeline* pipeline = nullptr; // built-in or material shader
        // The LOD-crossfade (dithered) pipeline; null when the draw cannot fade.
        const rhi::ManagedPipeline* fade_pipeline = nullptr;
        GBufferAlphaMode         alpha = GBufferAlphaMode::opaque;
        std::string_view         module{}; // the material's program (empty: built-in)
    };

    // Creates the pipelines of every alpha mode of material module `module`
    // (its program `shader`), from the pass's shared pipeline state.
    [[nodiscard]] std::expected<void, core::Error>
    create_variants(rhi::PipelineCache& cache, const std::string& module,
                    const rhi::LoadedShader& shader);

    // The built-in program's pipeline for `variant` (relief variants are
    // created by prewarm_relief, or here on first use).
    [[nodiscard]] std::expected<const rhi::ManagedPipeline*, core::Error>
    builtin_pipeline(const GBufferVariant& variant);

    [[nodiscard]] VkImageView texture_view_or_fallback(
        const asset::AssetHandle<asset::TextureAsset>& handle) const;

    const rhi::Device*   device_    = nullptr;   // non-owning
    rhi::GpuAllocator*   allocator_ = nullptr;   // non-owning
    // STORAGE when the device supports it for the albedo format: the grass
    // ground cover (GrassPass) tints the ground's albedo in place.
    VkImageUsageFlags    albedo_storage_ = 0;
    VkImageUsageFlags    material_storage_ = 0; // R14.1: the weather GBuffer pass
    VkImageUsageFlags    emissive_storage_ = 0; // R24.3: decals add emission in place

    rhi::DescriptorBufferFunctions db_fns_{};
    rhi::DescriptorSetLayout       material_layout_;
    std::map<GBufferVariant, rhi::ManagedPipeline> pipelines_;
    MaterialPipelines              materials_; // authored material shaders, by name
    // The pick pass's twins of both (add_pick_to_graph); the built-in ones
    // are created on the first pick (ensure_pick_pipelines).
    std::map<GBufferVariant, rhi::ManagedPipeline> pick_pipelines_;
    // Non-owning: the lazily built twins (pick pipelines; R28 relief variants).
    rhi::PipelineCache*       cache_ = nullptr;
    const rhi::LoadedShader*  gbuffer_shader_ = nullptr; // the built-in program (cache-owned)
    MaterialPipelines              pick_materials_;

    std::chrono::steady_clock::time_point epoch_{};
    std::optional<float>                  fixed_time_;
    std::optional<float>                  season_phase_;
    std::optional<glm::vec3>              sun_;
    bool                                  relief_ = true;
    bool                                  relief_ready_ = false; // prewarm_relief ran

    rhi::Sampler         sampler_;            // shared sampler (binding 6)
    float                lod_bias_ = 0.0F;    // the sampler's mipLodBias
    asset::TextureAsset  fallback_texture_;   // 1x1 white, for unbound slots
    asset::MaterialAsset default_material_;   // white, untextured

    // Per-frame, rebuilt each add_to_graph call.
    InstanceBuffer                     instances_;
    InstanceBuffer                     motion_;
    // R6 / R9.4: the camera's GPU instance cull (one view).
    InstanceCuller                     culler_;
    // R14.2: the wind at the bending instances' roots, and this frame's binding.
    FoliageWindPass                    wind_pass_;
    FoliageWindInput                   wind_input_{};
    FoliageWindBinding                 frame_wind_{};
    rhi::ResourceHandle                frame_gpu_wind_{}; // the list's GPU wind (R14.4), for the pick pass
    std::shared_ptr<InstanceLodHistory> lod_history_;
    LodSettings                        lod_settings_{};
    std::uint32_t                      lod_slots_ = 0;
    std::uint32_t                      dither_frame_ = 0; // set_lod: crossfade dither sequence
    VkDeviceAddress                    frame_instances_ = 0;
    VkDeviceAddress                    frame_motion_ = 0;
    GBufferPushConstants               frame_push_{};
    float                              alpha_hash_ = -1.0F; // set_alpha_hash
    std::vector<rhi::DescriptorBuffer> frame_descriptors_;
    std::vector<FrameDraw>             frame_draws_; // opaque variants first, then masked
};

} // namespace engine::renderer
