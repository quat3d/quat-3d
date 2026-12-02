#include "engine/renderer/foliage_wind_pass.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <utility>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/material_foliage.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"
#include "engine/weather/wind_field.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

constexpr VkShaderStageFlags kComputeStage = VK_SHADER_STAGE_COMPUTE_BIT;
constexpr std::uint32_t kGroupSize = 64; // foliage_wind_sample.slang numthreads
// The input buffer: the frame record, then (16-byte aligned) the draw
// records, then the instance -> draw indices.
constexpr VkDeviceSize kDrawsOffset = 256;
static_assert(kDrawsOffset >= sizeof(FoliageWindFrame));
constexpr VkDeviceSize kMinOutputBytes = 256 * sizeof(InstanceWind);

} // namespace

FoliageWindInput make_foliage_wind_input(const weather::WindFieldParams& current,
                                         const weather::WindFieldParams& previous,
                                         double time_s, double prev_time_s) {
    FoliageWindInput in;
    in.enabled = true;
    in.frame.current = pack_wind_field(current, glm::vec2(0.0F), wind_field_texel_m);
    in.frame.previous = pack_wind_field(previous, glm::vec2(0.0F), wind_field_texel_m);
    const double t = std::fmod(std::max(time_s, 0.0), k_foliage_wind_period_s);
    // Last frame's time stays continuous with this frame's across the wrap
    // (it may then be slightly negative), so velocity never sees the jump.
    const double dt = std::clamp(time_s - prev_time_s, 0.0, 1.0);
    in.frame.time = glm::vec4(static_cast<float>(t), static_cast<float>(t - dt), 0.0F, 0.0F);
    return in;
}

void apply_foliage_wind(DrawItem& item, const FoliageWindTuning& tuning) {
    if (item.mesh == nullptr || item.material == nullptr ||
        item.skinned_vertices != VK_NULL_HANDLE || !asset::material_is_foliage(*item.material)) {
        return;
    }
    item.wind = make_foliage_wind_part(
        tuned(asset::foliage_wind_settings(item.material->params), tuning), item.mesh->bounds,
        glm::mat4(1.0F));
    if (item.wind.moves()) item.bounds = foliage_wind_bounds(item.mesh->bounds, item.wind);
}

FoliageWindLayout foliage_wind_layout(const InstancedDrawList& list) {
    FoliageWindLayout out;
    out.draw_index.assign(list.draws.size(), foliage_wind_none);
    for (std::size_t i = 0; i < list.draws.size(); ++i) {
        const InstancedDraw& d = list.draws[i];
        if (!d.wind.moves() || d.instance_count == 0 ||
            std::size_t{d.first_instance} + d.instance_count > list.instances.size()) {
            continue;
        }
        const auto it = std::find(out.draws.begin(), out.draws.end(), d.wind);
        out.draw_index[i] = static_cast<std::uint32_t>(it - out.draws.begin());
        if (it == out.draws.end()) out.draws.push_back(d.wind);
    }
    if (out.draws.empty()) return out;
    out.instance_draw.assign(list.instances.size(), foliage_wind_none);
    for (std::size_t i = 0; i < list.draws.size(); ++i) {
        if (out.draw_index[i] == foliage_wind_none) continue;
        const InstancedDraw& d = list.draws[i];
        std::fill_n(out.instance_draw.begin() + d.first_instance, d.instance_count,
                    out.draw_index[i]);
    }
    return out;
}

std::expected<FoliageWindPass, core::Error>
FoliageWindPass::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                        rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    FoliageWindPass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    auto shader = cache.load(cooked_shader_dir + "/foliage_wind_sample.spv");
    if (!shader) return std::unexpected(shader.error());
    const VkPushConstantRange pc{kComputeStage, 0, sizeof(FoliageWindPush)};
    rhi::ComputePipeline::CreateInfo info{};
    info.shader = *shader;
    info.push_constants = {&pc, 1};
    auto pipeline = cache.create_compute_pipeline(info);
    if (!pipeline) return std::unexpected(pipeline.error());
    out.pipeline_ = std::move(*pipeline);
    return out;
}

std::expected<FoliageWindBinding, core::Error>
FoliageWindPass::add_to_graph(rhi::RenderGraph& graph, const char* name,
                              const InstancedDrawList& list, VkDeviceAddress instances,
                              VkDeviceAddress motion, const FoliageWindInput& input) {
    FoliageWindBinding binding;
    if (!input.enabled || !valid() || instances == 0) return binding;
    FoliageWindLayout layout = foliage_wind_layout(list);
    binding.draw_index = std::move(layout.draw_index);
    if (layout.draws.empty()) {
        binding.draw_index.assign(list.draws.size(), foliage_wind_none);
        return binding;
    }
    const auto count = static_cast<std::uint32_t>(list.instances.size());

    // Inputs: frame | draws | instance -> draw.
    const VkDeviceSize draws_bytes = layout.draws.size() * sizeof(FoliageWindDraw);
    const VkDeviceSize index_offset = kDrawsOffset + draws_bytes;
    std::vector<std::byte> bytes(index_offset + count * sizeof(std::uint32_t));
    std::memcpy(bytes.data(), &input.frame, sizeof(FoliageWindFrame));
    std::memcpy(bytes.data() + kDrawsOffset, layout.draws.data(), draws_bytes);
    std::memcpy(bytes.data() + index_offset, layout.instance_draw.data(),
                count * sizeof(std::uint32_t));
    auto base = inputs_.upload_bytes(*device_, *allocator_, bytes.data(), bytes.size());
    if (!base) return std::unexpected(base.error());

    const VkDeviceSize out_bytes = VkDeviceSize{count} * sizeof(InstanceWind);
    if (out_bytes > output_capacity_) {
        const VkDeviceSize capacity = std::max(kMinOutputBytes, std::bit_ceil(out_bytes));
        auto buffer = allocator_->create_buffer(
            capacity,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT, // tests read it back
            VMA_MEMORY_USAGE_AUTO, 0);
        if (!buffer) return fail(std::string("foliage wind buffer: ") + buffer.error().message);
        output_ = std::move(*buffer);
        output_address_ = rhi::buffer_device_address(device_->handle(), output_);
        output_capacity_ = capacity;
    }

    FoliageWindPush push;
    push.frame = *base;
    push.instances = instances;
    push.motion = motion;
    push.has_motion = motion != 0 ? 1U : 0U;
    push.draws = *base + kDrawsOffset;
    push.draw_index = *base + index_offset;
    push.out = output_address_;
    push.count = count;

    binding.wind = output_address_;
    binding.draws = push.draws;
    binding.buffer = graph.import_buffer(name, output_.handle(), output_capacity_);
    const VkPipeline pipeline = pipeline_.handle();
    const VkPipelineLayout pipeline_layout = pipeline_.layout();
    graph.add_pass(name, rhi::PassType::compute)
        .writes(binding.buffer, rhi::ResourceUsage::buffer_write_compute)
        .execute([pipeline, pipeline_layout, push](rhi::PassContext& ctx) {
            VkCommandBuffer cmd = ctx.cmd();
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
            vkCmdPushConstants(cmd, pipeline_layout, kComputeStage, 0, sizeof(push), &push);
            vkCmdDispatch(cmd, (push.count + kGroupSize - 1) / kGroupSize, 1, 1);
        });
    return binding;
}

} // namespace engine::renderer
