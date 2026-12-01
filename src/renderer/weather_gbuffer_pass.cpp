#include "engine/renderer/weather_gbuffer_pass.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/weather/rain_occlusion.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

constexpr VkShaderStageFlags kComputeStage = VK_SHADER_STAGE_COMPUTE_BIT;
constexpr VkFormat kFallbackFormat = VK_FORMAT_R32_SFLOAT;
// The terrain's shape fades into the noise field over the last tenth of the
// bound tiles' reach.
constexpr float kReachFadeStart = 0.9F;

// Mirrors WeatherGBufferConstants in weather_gbuffer.slang (std140).
struct WeatherGBufferConstants {
    glm::mat4 inv_view_proj{1.0F};
    glm::vec4 camera_pos{0.0F};
    glm::vec4 weather{0.0F};     // wetness, puddle level, ripple strength, ripple time
    glm::vec4 rain_origin{0.0F}; // top-plane centre, half extent
    glm::vec4 rain_u{0.0F};      // axis, depth range m
    glm::vec4 rain_v{0.0F};      // axis, depth bias
    glm::vec4 rain_fall{0.0F};   // fall direction, resolution
    glm::vec4 rain_misc{0.0F};   // map bound
    glm::vec4 terrain_rect[k_weather_terrain_tiles]{}; // origin XZ, size, base y
    glm::vec4 terrain_info[k_weather_terrain_tiles]{}; // 1 / resolution, metres per texel
    glm::vec4 terrain_misc{0.0F}; // tile count, fade start m, fade end m
};
static_assert(sizeof(WeatherGBufferConstants) == 320,
              "must match weather_gbuffer.slang WeatherGBufferConstants");

// weather_gbuffer.slang's resources by name; slots_ holds their reflected
// bindings in this order.
enum Slot : std::uint8_t {
    s_frame, s_depth, s_albedo, s_normal_in, s_normal, s_material, s_water, s_rain_occlusion,
    s_terrain_sampler, s_terrain_height0, s_terrain_height1, s_terrain_height2,
    s_terrain_height3, s_terrain_attr0, s_terrain_attr1, s_terrain_attr2, s_terrain_attr3,
    s_count
};
constexpr std::array<rhi::BindingRequest, s_count> kResources{{
    {"g_frame", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_depth", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_albedo", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_normal_in", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_normal", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_material", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_water", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_rain_occlusion", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_sampler", VK_DESCRIPTOR_TYPE_SAMPLER},
    {"g_terrain_height0", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_height1", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_height2", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_height3", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_attr0", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_attr1", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_attr2", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
    {"g_terrain_attr3", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
}};

[[nodiscard]] float flag(bool b) { return b ? 1.0F : 0.0F; }

[[nodiscard]] bool usable(const TerrainHeightTile& t) {
    return t.view != VK_NULL_HANDLE && t.attributes != VK_NULL_HANDLE && t.resolution >= 2 &&
           std::isfinite(t.size_m) && t.size_m > 0.0F;
}

} // namespace

PuddleTerrainReach puddle_terrain_reach(std::span<const TerrainHeightTile> nearest_first,
                                        glm::vec2 centre, float radius_m,
                                        std::size_t max_tiles) {
    PuddleTerrainReach out;
    out.reach_m = std::isfinite(radius_m) ? std::max(radius_m, 0.0F) : 0.0F;
    max_tiles = std::min(max_tiles, k_weather_terrain_tiles);
    for (const TerrainHeightTile& t : nearest_first) {
        if (!usable(t)) continue;
        if (out.count == max_tiles) {
            // The nearest tile left out: inside this distance every terrain
            // point lies on a bound tile.
            const glm::vec2 nearest = glm::clamp(centre, t.origin_xz, t.origin_xz + t.size_m);
            out.reach_m = std::min(out.reach_m, glm::length(nearest - centre));
            break;
        }
        ++out.count;
    }
    return out;
}

std::expected<WeatherGBufferPass, core::Error>
WeatherGBufferPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                           rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    // The pass writes GBuffer formats as storage images (mandatory for RGBA8
    // in Vulkan; R16G16F and R8 come with the extended formats the device
    // already requires).
    for (const VkFormat format : {gbuffer_albedo_format, gbuffer_normal_format,
                                  gbuffer_material_format, standing_water_format}) {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(device.physical_device(), format, &props);
        if ((props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) == 0) {
            return fail("weather gbuffer pass: a GBuffer format has no storage-image support");
        }
    }
    WeatherGBufferPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.db_fns_ = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!out.db_fns_.valid()) {
        return fail("weather gbuffer pass: descriptor buffer functions unavailable");
    }
    auto shader = cache.load(cooked_shader_dir + "/weather_gbuffer.spv");
    if (!shader) return std::unexpected(shader.error());
    auto bindings = rhi::reflected_bindings((*shader)->reflection, kResources, kComputeStage);
    if (!bindings) return fail("weather gbuffer pass: " + bindings.error().message);
    static_assert(s_count == k_slot_count, "k_slot_count must match kResources");
    for (std::size_t i = 0; i < s_count; ++i) out.slots_[i] = (*bindings)[i].binding;
    auto layout = rhi::DescriptorSetLayout::create(device, out.db_fns_, *bindings);
    if (!layout) return std::unexpected(layout.error());
    out.layout_ = std::move(*layout);

    const VkDescriptorSetLayout set_layout = out.layout_.handle();
    rhi::ComputePipeline::CreateInfo info{};
    info.shader = *shader;
    info.set_layouts = {&set_layout, 1};
    auto pipeline = cache.create_compute_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    out.pipeline_ = std::move(*pipeline);

    const VkDevice vk = device.handle();
    rhi::SamplerDesc terrain; // linear, clamp to edge (as the grass samples the tiles)
    auto sampler = rhi::create_sampler(vk, terrain);
    if (!sampler) return std::unexpected(sampler.error());
    out.terrain_sampler_ = std::move(*sampler);

    // Stand-in for unbound tile slots and a missing rain map (never read).
    auto fallback = allocator.create_image(kFallbackFormat, {1, 1}, VK_IMAGE_USAGE_SAMPLED_BIT);
    if (!fallback) return std::unexpected(fallback.error());
    out.fallback_ = std::move(*fallback);
    auto view = rhi::create_image_view(vk, out.fallback_.handle(), kFallbackFormat);
    if (!view) return std::unexpected(view.error());
    out.fallback_view_ = std::move(*view);

    auto constants = allocator.create_buffer(
        sizeof(WeatherGBufferConstants),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    if (!constants) return std::unexpected(constants.error());
    out.constants_ = std::move(*constants);
    return out;
}

std::expected<rhi::ResourceHandle, core::Error>
WeatherGBufferPass::add_to_graph(rhi::RenderGraph& graph, GBufferTargets& gbuffer,
                                 const WeatherGBufferInputs& in) {
    const WeatherSurfaces w = in.weather.sanitized();
    if (w.wetness <= 0.0F) return rhi::ResourceHandle{};

    auto db = rhi::DescriptorBuffer::create(*device_, *allocator_, db_fns_, layout_);
    if (!db) return std::unexpected(db.error());
    frame_descriptor_ = std::move(*db);

    WeatherGBufferConstants c{};
    c.inv_view_proj = in.inv_view_proj;
    c.camera_pos = glm::vec4(in.camera_pos, 0.0F);
    const PrecipitationLighting& rain = in.precipitation;
    c.weather = {w.wetness, w.puddle_level(), std::clamp(rain.ripples, 0.0F, 1.0F), rain.time_s};
    const rhi::ResourceHandle rain_map = rain.occlusion;
    const weather::RainOcclusionFrame& rf = rain.frame;
    c.rain_origin = {rf.origin, rf.half_extent_m};
    c.rain_u = {rf.axis_u, rf.depth_m};
    c.rain_v = {rf.axis_v, weather::rain_occlusion_bias(rf)};
    c.rain_fall = {rf.fall, static_cast<float>(rf.resolution)};
    c.rain_misc = {flag(rain_map.valid()), 0.0F, 0.0F, 0.0F};

    std::array<VkImageView, k_weather_terrain_tiles> heights{};
    std::array<VkImageView, k_weather_terrain_tiles> attributes{};
    std::size_t count = 0;
    const std::size_t bound = std::min(in.terrain_reach.count, k_weather_terrain_tiles);
    for (const TerrainHeightTile& t : in.terrain) {
        if (count == bound) break;
        if (!usable(t)) continue;
        const float res = static_cast<float>(t.resolution);
        c.terrain_rect[count] = {t.origin_xz, t.size_m, t.base_y};
        c.terrain_info[count] = {1.0F / res, t.size_m / (res - 1.0F), 0.0F, 0.0F};
        heights[count] = t.view;
        attributes[count] = t.attributes;
        ++count;
    }
    // Without tiles nothing fades (no terrain shape to fade out).
    const float reach = count > 0 ? in.terrain_reach.reach_m : std::numeric_limits<float>::max();
    c.terrain_misc = {static_cast<float>(count), kReachFadeStart * reach, reach, 0.0F};
    std::memcpy(constants_.mapped(), &c, sizeof(c));
    if (auto f = constants_.flush(0, sizeof(c)); !f) return std::unexpected(f.error());

    // The wet normal target (see weather_gbuffer.slang): GBuffer usage, so
    // every later reader treats it as the GBuffer's normal.
    const rhi::ResourceHandle normal_in = gbuffer.normal;
    const rhi::ResourceHandle normal = graph.create_transient_image(
        "gbuffer_normal_wet", gbuffer_normal_format, in.extent,
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    const rhi::ResourceHandle water = graph.create_transient_image(
        "standing_water", standing_water_format, in.extent,
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    const rhi::ResourceHandle fallback = graph.import_image(
        "weather_gbuffer_fallback", fallback_.handle(), fallback_view_.handle(), kFallbackFormat,
        {1, 1}, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    auto pass = graph.add_pass("weather_gbuffer", rhi::PassType::compute);
    pass.reads(gbuffer.depth, rhi::ResourceUsage::sampled_compute)
        .reads(fallback, rhi::ResourceUsage::sampled_compute)
        .reads(normal_in, rhi::ResourceUsage::sampled_compute)
        .writes(gbuffer.albedo, rhi::ResourceUsage::storage_read_write)
        .writes(normal, rhi::ResourceUsage::storage_write)
        .writes(gbuffer.material, rhi::ResourceUsage::storage_read_write)
        .writes(water, rhi::ResourceUsage::storage_write);
    if (rain_map.valid()) pass.reads(rain_map, rhi::ResourceUsage::sampled_compute);
    const VkDeviceAddress constants_address =
        rhi::buffer_device_address(device_->handle(), constants_);
    const VkExtent2D extent = in.extent;
    const GBufferTargets targets = gbuffer;
    pass.execute([this, targets, normal_in, normal, water, fallback, rain_map, heights, attributes,
                  extent, constants_address](rhi::PassContext& ctx) {
        const VkCommandBuffer cmd = ctx.cmd();
        constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        constexpr VkImageLayout rw = VK_IMAGE_LAYOUT_GENERAL;
        rhi::DescriptorBuffer& d = frame_descriptor_;
        const auto& s = slots_;
        const VkImageView standin = ctx.resolve(fallback).view;
        d.write_uniform_buffer(s[s_frame], constants_address, sizeof(WeatherGBufferConstants));
        d.write_sampled_image(s[s_depth], ctx.resolve(targets.depth).view, ro);
        d.write_storage_image(s[s_albedo], ctx.resolve(targets.albedo).view, rw);
        d.write_sampled_image(s[s_normal_in], ctx.resolve(normal_in).view, ro);
        d.write_storage_image(s[s_normal], ctx.resolve(normal).view, rw);
        d.write_storage_image(s[s_material], ctx.resolve(targets.material).view, rw);
        d.write_storage_image(s[s_water], ctx.resolve(water).view, rw);
        d.write_sampled_image(s[s_rain_occlusion],
                              rain_map.valid() ? ctx.resolve(rain_map).view : standin, ro);
        d.write_sampler(s[s_terrain_sampler], terrain_sampler_.handle());
        for (std::size_t k = 0; k < k_weather_terrain_tiles; ++k) {
            const auto or_standin = [&](VkImageView v) { return v != VK_NULL_HANDLE ? v : standin; };
            d.write_sampled_image(s[s_terrain_height0 + k], or_standin(heights[k]), ro);
            d.write_sampled_image(s[s_terrain_attr0 + k], or_standin(attributes[k]), ro);
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_.handle());
        d.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_.layout(), 0);
        vkCmdDispatch(cmd, (extent.width + 7) / 8, (extent.height + 7) / 8, 1);
    });
    gbuffer.normal = normal; // the frame reads the wet normal from here on
    return water;
}

} // namespace engine::renderer
