// PrecipitationPass: creation, frame constants and the simulation (R13.2).
// The draw pass is in precipitation_draw.cpp; see precipitation_pass.hpp.

#include "engine/renderer/precipitation_pass.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>

#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/weather/wind_field.hpp"
#include "precipitation_internal.hpp"

namespace engine::renderer {

namespace {

namespace w = weather;

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"precipitation pass: " + std::move(what)});
}

constexpr std::array<rhi::BindingRequest, 5> kSimResources{{
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_particles", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_wind", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_occlusion", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
}};

constexpr std::array<rhi::BindingRequest, 15> kDrawResources{{
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_particles", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_bolt", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_occlusion", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_depth", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_cluster_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_lights", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cluster_grid", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cluster_indices", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_gi_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_gi_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_gi_visibility", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_gi_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
}};

constexpr VkDeviceSize kParticleBytes =
    VkDeviceSize{w::k_precipitation_capacity} * sizeof(w::PrecipitationParticle);
constexpr VkDeviceSize kBoltBytes = VkDeviceSize{w::k_bolt_max_segments} * sizeof(BoltSegmentGpu);
constexpr std::array<w::PrecipitationLayer, 2> kLayers{w::k_near_layer, w::k_mid_layer};
constexpr std::array<std::uint32_t, 2> kLayerBase{0U, w::k_near_layer.capacity};
constexpr float kTimeWrapS = 3600.0F; // flutter / scrolling phases (seconds)
constexpr float kSplashCycleWrap = 65536.0F;

[[nodiscard]] std::expected<rhi::GpuBuffer, core::Error>
host_buffer(rhi::GpuAllocator& allocator, VkDeviceSize size, VkBufferUsageFlags usage) {
    return allocator.create_buffer(
        size, usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

void store(glm::vec4 (&out)[4], const glm::mat4& m) {
    for (int c = 0; c < 4; ++c) out[c] = m[c];
}

[[nodiscard]] float wrapped(double v, double period) {
    double r = std::fmod(v, period);
    if (r < 0.0) r += period;
    return static_cast<float>(r);
}

// Visibility (m) in precipitation, log-interpolated between rain and snow.
[[nodiscard]] float visibility_m(float intensity, float share) {
    const float i = std::clamp(intensity, 0.0F, 1.0F);
    const float rain = std::log(20000.0F) - 3.0F * i;   // 1 km at a downpour
    // #669: ~500 m in heavy snow. The old 250 m (k = 0.0156 /m) laid a milky
    // veil over the frame; falling snow is made of the flakes themselves.
    const float snow = std::log(20000.0F) - 3.7F * i;
    const float s = std::clamp(share, 0.0F, 1.0F);
    return std::exp(rain * (1.0F - s) + snow * s);
}

[[nodiscard]] VkPipelineColorBlendAttachmentState premultiplied() {
    VkPipelineColorBlendAttachmentState b{};
    b.blendEnable = VK_TRUE;
    b.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    b.colorBlendOp = VK_BLEND_OP_ADD;
    b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; // keep the HDR's alpha
    b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    b.alphaBlendOp = VK_BLEND_OP_ADD;
    b.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                       VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    return b;
}

// A 1x1 image cleared to `value` in the graph (stands in for a missing input).
[[nodiscard]] rhi::ResourceHandle stub_image(rhi::RenderGraph& graph, const char* name,
                                             VkFormat format, float value) {
    const rhi::ResourceHandle h = graph.create_transient_image(
        name, format, {1, 1}, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    (void)graph.add_pass(name, rhi::PassType::transfer)
        .writes(h, rhi::ResourceUsage::transfer_dst)
        .execute([h, value](rhi::PassContext& ctx) {
            VkClearColorValue c{};
            c.float32[0] = value;
            c.float32[1] = value;
            c.float32[2] = value;
            c.float32[3] = value;
            VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(ctx.cmd(), ctx.resolve(h).image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &range);
        });
    return h;
}

} // namespace

float precipitation_extinction(float intensity, float snow_share) {
    if (!(intensity > 0.0F)) return 0.0F;
    return 3.912F / visibility_m(intensity, snow_share);
}

w::PrecipitationStepParams precipitation_step_params(const PrecipitationFrame& f,
                                                     std::uint32_t layer) {
    const w::PrecipitationLayer& l = kLayers[std::min<std::uint32_t>(layer, 1)];
    const float melt = w::sleet_mixing(f.temperature_c);
    w::PrecipitationStepParams p;
    p.centre = w::layer_centre(l, f.camera, f.camera_forward);
    p.half_extents = l.half_extents;
    p.seed = k_precipitation_layer_seeds[std::min<std::uint32_t>(layer, 1)];
    p.dt = std::max(f.dt, 0.0F);
    p.time_s = wrapped(f.time_s, kTimeWrapS);
    p.snow_share = std::clamp(f.snow_share, 0.0F, 1.0F);
    p.melt = melt;
    p.rain_lambda = w::marshall_palmer_lambda(w::rain_rate_mm_h(f.intensity));
    p.snow_lambda = w::snow_size_lambda(w::snow_rate_mm_h(f.intensity));
    // Particles fall through the lowest few metres: the 10 m wind scaled to
    // ~4 m above the ground (log profile).
    p.wind_factor = w::wind_profile(4.0F);
    p.flutter = 0.25F + 0.6F * std::clamp(f.turbulence, 0.0F, 1.0F);
    return p;
}

PrecipitationFrameGpu pack_precipitation_frame(const PrecipitationFrame& f,
                                               std::uint32_t frame_index) {
    PrecipitationFrameGpu g;
    const glm::mat4 vp = f.proj * f.view;
    store(g.view_proj, vp);
    store(g.inv_view_proj, glm::inverse(vp));
    store(g.view, f.view);
    store(g.inv_proj, glm::inverse(f.proj));
    g.camera = {f.camera, std::max(f.dt, 0.0F)};
    g.camera_velocity = {f.camera_velocity, std::max(f.streak_exposure_s, 0.0F)};
    const bool pre_ok = std::isfinite(f.pre_exposure) && f.pre_exposure > 0.0F;
    g.sun_direction = {glm::vec3(f.sun.direction), pre_ok ? f.pre_exposure : 1.0F};
    g.sun_color = {glm::vec3(f.sun.color) * f.sun.color.w * std::clamp(f.sun_transmission, 0.0F, 1.0F),
                   0.0F};
    const float width = static_cast<float>(std::max(f.extent.width, 1U));
    const float height = static_cast<float>(std::max(f.extent.height, 1U));
    g.screen = {width, height, 1.0F / width, 1.0F / height};

    const float intensity = std::clamp(f.intensity, 0.0F, 1.0F);
    const glm::vec2 haze = w::haze_ramp(w::k_near_layer);
    for (std::uint32_t k = 0; k < 2; ++k) {
        const w::PrecipitationStepParams p = precipitation_step_params(f, k);
        // w: the haze ramp's end (near), the layer's coverage (mid; the far
        // sheets make up what it leaves of the near layer's).
        g.layer_centre[k] = {p.centre, k == 0 ? haze.y : w::layer_coverage(kLayers[k])};
        g.layer_half[k] = {p.half_extents, kLayers[k].size_scale};
    }
    g.layer_range = {kLayerBase[0], w::active_particles(kLayers[0], intensity), kLayerBase[1],
                     w::active_particles(kLayers[1], intensity)};
    const w::PrecipitationStepParams p0 = precipitation_step_params(f, 0);
    g.micro = {p0.snow_share, p0.melt, p0.rain_lambda, p0.snow_lambda};
    g.motion = {p0.wind_factor, p0.flutter, p0.time_s, intensity};
    g.wind_rect = {glm::vec3(f.wind.rect), f.wind.valid() ? 1.0F : 0.0F};
    g.wind_mean = {f.wind_mean, 0.0F};

    const w::RainOcclusionFrame& o = f.occlusion;
    store(g.occ_view_proj, o.view_proj());
    g.occ_origin = {o.origin, o.half_extent_m};
    g.occ_u = {o.axis_u, o.depth_m};
    g.occ_v = {o.axis_v, w::rain_occlusion_bias(o)};
    g.occ_fall = {o.fall, static_cast<float>(o.resolution)};

    // The splash window is centred on the near layer's box (ahead of the
    // camera), where the splashes are seen.
    const glm::vec3 near_centre = precipitation_step_params(f, 0).centre;
    const glm::ivec2 base = w::splash_base_cell({near_centre.x, near_centre.z});
    const float rate = std::clamp(intensity * std::clamp(f.splash_density, 0.0F, 2.0F), 0.0F, 1.0F);
    g.splash_cell = {base.x, base.y, static_cast<int>(k_splash_seed & 0x7FFFFFFFU),
                     static_cast<int>(w::k_splash_slots)};
    g.splash = {wrapped(f.time_s / w::k_rain_splash_life_s, kSplashCycleWrap),
                wrapped(f.time_s / w::k_snow_puff_life_s, kSplashCycleWrap), rate, p0.snow_share};
    // Look: drop opacity, flake size (drawn 5x true size, as before, but never above a few
    // pixels: true-size flakes vanish at third-person distances, #669), splash
    // opacity, far sheets.
    g.look = {0.6F, 5.0F, 0.8F, f.far_layer ? 1.0F : 0.0F};
    const float mean_fall = w::mean_fall_speed(intensity, p0.snow_share, p0.melt);
    // Far: haze extinction and ramp start, each sheet's opacity (nine sheets
    // a factor 1.37 apart, precipitation_draw.slang), the mean fall speed.
    g.far = {precipitation_extinction(intensity, p0.snow_share), haze.x, 0.25F, mean_fall};
    g.ambient = {0.08F, 0.09F, 0.1F, 1.0F};
    g.seeds = {k_precipitation_layer_seeds[0], k_precipitation_layer_seeds[1], frame_index, 0U};
    return g;
}

PrecipitationPass::PrecipitationPass() = default;
PrecipitationPass::~PrecipitationPass() = default;
PrecipitationPass::PrecipitationPass(PrecipitationPass&&) noexcept = default;
PrecipitationPass& PrecipitationPass::operator=(PrecipitationPass&&) noexcept = default;

std::expected<PrecipitationPass, core::Error>
PrecipitationPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                          rhi::PipelineCache& cache, const std::string& dir,
                          std::uint32_t frames_in_flight) {
    PrecipitationPass out;
    out.state_ = std::make_unique<State>();
    State& s = *out.state_;
    s.device = &device;
    s.allocator = &allocator;
    s.fns = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!s.fns.valid()) return fail("descriptor buffer functions unavailable");

    // ---- Simulation ----------------------------------------------------------
    auto sim = cache.load(dir + "/precipitation_sim.spv");
    if (!sim) return std::unexpected(sim.error());
    auto sim_bindings =
        rhi::reflected_bindings((*sim)->reflection, kSimResources, VK_SHADER_STAGE_COMPUTE_BIT);
    if (!sim_bindings) return fail("precipitation_sim: " + sim_bindings.error().message);
    s.sim_slots = std::move(*sim_bindings);
    auto sim_layout = rhi::DescriptorSetLayout::create(device, s.fns, s.sim_slots);
    if (!sim_layout) return std::unexpected(sim_layout.error());
    s.sim_layout = std::move(*sim_layout);
    const VkDescriptorSetLayout sim_set = s.sim_layout.handle();
    const VkPushConstantRange sim_push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PrecipitationSimPush)};
    for (auto [entry, pipeline] : std::array<std::pair<const char*, rhi::ManagedPipeline*>, 2>{
             {{"init_main", &s.init}, {"simulate_main", &s.simulate}}}) {
        rhi::ComputePipeline::CreateInfo ci{};
        ci.shader = *sim;
        ci.entry = entry;
        ci.set_layouts = {&sim_set, 1};
        ci.push_constants = {&sim_push, 1};
        auto p = cache.create_compute_pipeline(ci);
        if (!p) return std::unexpected(p.error());
        *pipeline = std::move(*p);
    }

    // ---- Drawing --------------------------------------------------------------
    constexpr VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    auto draw = cache.load(dir + "/precipitation_draw.spv");
    if (!draw) return std::unexpected(draw.error());
    auto draw_bindings = rhi::reflected_bindings((*draw)->reflection, kDrawResources, stages);
    if (!draw_bindings) return fail("precipitation_draw: " + draw_bindings.error().message);
    s.draw_slots = std::move(*draw_bindings);
    auto draw_layout = rhi::DescriptorSetLayout::create(device, s.fns, s.draw_slots);
    if (!draw_layout) return std::unexpected(draw_layout.error());
    s.draw_layout = std::move(*draw_layout);
    const VkDescriptorSetLayout draw_set = s.draw_layout.handle();
    const VkPushConstantRange draw_push{stages, 0, sizeof(PrecipitationDrawPush)};
    // The reactive mask is rendered to and blended (MAX).
    VkFormatProperties reactive_props{};
    vkGetPhysicalDeviceFormatProperties(device.physical_device(), precipitation_reactive_format,
                                        &reactive_props);
    if ((reactive_props.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT) == 0 ||
        (reactive_props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) == 0) {
        return fail("R8_UNORM cannot be blended into and sampled");
    }
    const std::array<VkFormat, 2> formats{hdr_color_format, precipitation_reactive_format};
    VkPipelineColorBlendAttachmentState max_blend{};
    max_blend.blendEnable = VK_TRUE;
    max_blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    max_blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    max_blend.colorBlendOp = VK_BLEND_OP_MAX;
    max_blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    max_blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    max_blend.alphaBlendOp = VK_BLEND_OP_MAX;
    max_blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
    const std::array<VkPipelineColorBlendAttachmentState, 2> blends{premultiplied(), max_blend};
    struct Entry {
        const char*           vertex;
        const char*           fragment;
        VkCompareOp           compare;
        rhi::ManagedPipeline* pipeline;
    };
    for (const Entry& e : std::array<Entry, 4>{{
             {"vertex_far", "fragment_far", VK_COMPARE_OP_ALWAYS, &s.far_layer},
             {"vertex_bolt", "fragment_bolt", VK_COMPARE_OP_LESS_OR_EQUAL, &s.bolt},
             {"vertex_particles", "fragment_particles", VK_COMPARE_OP_LESS_OR_EQUAL, &s.particles},
             {"vertex_splash", "fragment_splash", VK_COMPARE_OP_LESS_OR_EQUAL, &s.splashes}}}) {
        rhi::GraphicsPipeline::CreateInfo gi{};
        gi.vertex = *draw;
        gi.fragment = *draw;
        gi.vertex_entry = e.vertex;
        gi.fragment_entry = e.fragment;
        gi.color_formats = formats;
        gi.blend_attachments = blends;
        gi.depth_format = gbuffer_depth_format;
        gi.depth_compare_op = e.compare; // standard [0, 1] depth (sky = 1)
        gi.depth_write = false;
        gi.cull_mode = VK_CULL_MODE_NONE;
        gi.set_layouts = {&draw_set, 1};
        gi.push_constants = {&draw_push, 1};
        auto p = cache.create_graphics_pipeline(gi);
        if (!p) return std::unexpected(p.error());
        *e.pipeline = std::move(*p);
    }

    // ---- Resources ------------------------------------------------------------
    auto particles = allocator.create_buffer(
        kParticleBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VMA_MEMORY_USAGE_AUTO, 0);
    if (!particles) return std::unexpected(particles.error());
    s.particle_buffer = std::move(*particles);
    auto sampler = rhi::create_sampler(device.handle(), rhi::SamplerAddress::clamp_to_edge);
    if (!sampler) return std::unexpected(sampler.error());
    s.sampler = std::move(*sampler);
    auto ibl = IblMaps::create_fallback(device, allocator);
    if (!ibl) return std::unexpected(ibl.error());
    s.fallback_ibl = std::move(*ibl);
    auto lights = EmptyLightClusters::create(device, allocator);
    if (!lights) return std::unexpected(lights.error());
    s.empty_lights = std::move(*lights);

    for (std::uint32_t i = 0; i < std::max(frames_in_flight, 1U); ++i) {
        PrecipitationSlot slot;
        auto frame = host_buffer(allocator, sizeof(PrecipitationFrameGpu),
                                 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        if (!frame) return std::unexpected(frame.error());
        slot.frame = std::move(*frame);
        auto bolt = host_buffer(allocator, kBoltBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (!bolt) return std::unexpected(bolt.error());
        slot.bolt = std::move(*bolt);
        auto sim_db = rhi::DescriptorBuffer::create(device, allocator, s.fns, s.sim_layout);
        if (!sim_db) return std::unexpected(sim_db.error());
        slot.sim_set = std::move(*sim_db);
        auto draw_db = rhi::DescriptorBuffer::create(device, allocator, s.fns, s.draw_layout);
        if (!draw_db) return std::unexpected(draw_db.error());
        slot.draw_set = std::move(*draw_db);
        s.slots.push_back(std::move(slot));
    }
    return out;
}

std::expected<PrecipitationOutput, core::Error>
PrecipitationPass::add_to_graph(rhi::RenderGraph& graph, std::uint32_t slot_index,
                                const PrecipitationFrame& frame, const PrecipitationTargets& targets) {
    if (!state_) return fail("not created");
    State& s = *state_;
    if (slot_index >= s.slots.size()) return fail("frame slot out of range");
    PrecipitationSlot& slot = s.slots[slot_index];
    const VkDevice vk = s.device->handle();

    // ---- Frame constants and the bolt ---------------------------------------------
    PrecipitationFrameGpu gpu = pack_precipitation_frame(frame, s.frame_index++);
    if (!targets.occlusion.valid()) {
        gpu.occ_fall.w = 1.0F; // the 1x1 stand-in
        gpu.occ_v.w = 1.0e9F;  // nothing is under cover
    }
    if (!targets.ibl.valid()) gpu.ambient.w = 0.0F;
    std::memcpy(slot.frame.mapped(), &gpu, sizeof(gpu));
    if (auto f = slot.frame.flush(0, sizeof(gpu)); !f) return std::unexpected(f.error());
    const auto segments = static_cast<std::uint32_t>(
        std::min<std::size_t>(frame.bolt.size(), w::k_bolt_max_segments));
    if (segments > 0) {
        auto* dst = static_cast<BoltSegmentGpu*>(slot.bolt.mapped());
        for (std::uint32_t i = 0; i < segments; ++i) {
            const w::BoltSegment& b = frame.bolt[i];
            dst[i] = {glm::vec4(b.a, b.width_m), glm::vec4(b.b, b.brightness)};
        }
        if (auto f = slot.bolt.flush(0, VkDeviceSize{segments} * sizeof(BoltSegmentGpu)); !f) {
            return std::unexpected(f.error());
        }
    }

    // ---- Inputs ---------------------------------------------------------------------
    const rhi::ResourceHandle particles = graph.import_buffer(
        "precipitation_particles", s.particle_buffer.handle(), kParticleBytes,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    const rhi::ResourceHandle occlusion =
        targets.occlusion.valid() ? targets.occlusion
                                  : stub_image(graph, "precipitation_no_occlusion",
                                               VK_FORMAT_R32_SFLOAT, 1.0F);
    const rhi::ResourceHandle wind =
        frame.wind.valid() ? frame.wind.texture
                           : stub_image(graph, "precipitation_no_wind", wind_field_format, 0.0F);

    // ---- Simulation -------------------------------------------------------------------
    const bool init = !s.initialised || frame.reset;
    if (init || frame.dt > 0.0F) {
        s.initialised = true;
        const auto& b = s.sim_slots;
        rhi::DescriptorBuffer& set = slot.sim_set;
        set.write_uniform_buffer(b[ps_frame].binding, rhi::buffer_device_address(vk, slot.frame),
                                 sizeof(PrecipitationFrameGpu));
        set.write_storage_buffer(b[ps_particles].binding,
                                 rhi::buffer_device_address(vk, s.particle_buffer), kParticleBytes);
        set.write_sampler(b[ps_sampler].binding, s.sampler.handle());
        std::array<PrecipitationSimPush, 2> pushes{};
        for (std::uint32_t k = 0; k < 2; ++k) {
            pushes[k] = {k, kLayerBase[k],
                         init ? kLayers[k].capacity : (k == 0 ? gpu.layer_range.y : gpu.layer_range.w), 0};
        }
        (void)graph.add_pass("precipitation_sim", rhi::PassType::compute)
            .reads(wind, rhi::ResourceUsage::sampled_compute)
            .reads(occlusion, rhi::ResourceUsage::sampled_compute)
            .writes(particles, rhi::ResourceUsage::buffer_write_compute)
            .execute([&s, &set, wind, occlusion, pushes, init](rhi::PassContext& ctx) {
                constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                set.write_sampled_image(s.sim_slots[ps_wind].binding, ctx.resolve(wind).view, ro);
                set.write_sampled_image(s.sim_slots[ps_occlusion].binding,
                                        ctx.resolve(occlusion).view, ro);
                const VkCommandBuffer cmd = ctx.cmd();
                const rhi::ManagedPipeline& pipeline = init ? s.init : s.simulate;
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.handle());
                set.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline.layout(), 0);
                for (const PrecipitationSimPush& push : pushes) {
                    if (push.count == 0) continue;
                    vkCmdPushConstants(cmd, pipeline.layout(), VK_SHADER_STAGE_COMPUTE_BIT, 0,
                                       sizeof(push), &push);
                    vkCmdDispatch(cmd, (push.count + 63) / 64, 1, 1);
                }
            });
    }

    PrecipitationOutput out;
    out.particles = particles;
    if (!targets.hdr.valid() || !targets.depth.valid()) return out;
    auto reactive = declare_precipitation_draw(s, slot, graph, frame, targets, particles, occlusion,
                                               segments);
    if (!reactive) return std::unexpected(reactive.error());
    out.reactive = *reactive;
    return out;
}

} // namespace engine::renderer
