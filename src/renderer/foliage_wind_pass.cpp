#include "engine/renderer/foliage_wind_pass.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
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

FoliageWindLayout foliage_wind_layout(const InstancedDrawList& list,
                                      std::uint32_t max_instances) {
    FoliageWindLayout out;
    out.draw_index.assign(list.draws.size(), foliage_wind_none);
    for (std::size_t i = 0; i < list.draws.size(); ++i) {
        const InstancedDraw& d = list.draws[i];
        // GPU-sourced draws (R14.4) have no CPU records to build work from:
        // they stay still.
        if (!d.wind.moves() || d.instance_count == 0 || d.source != InstanceSource::list ||
            std::size_t{d.first_instance} + d.instance_count > list.instances.size()) {
            continue;
        }
        if (out.work.size() + d.instance_count > max_instances) {
            out.skipped += d.instance_count;
            continue;
        }
        const auto it = std::find(out.draws.begin(), out.draws.end(), d.wind);
        const auto record = static_cast<std::uint32_t>(it - out.draws.begin());
        if (it == out.draws.end()) out.draws.push_back(d.wind);
        out.draw_index[i] = record;
        for (std::uint32_t k = 0; k < d.instance_count; ++k) {
            out.work.push_back({d.first_instance + k, record});
        }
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
    info.entry = "range_main";
    auto range = cache.create_compute_pipeline(info);
    if (!range) return std::unexpected(range.error());
    out.range_pipeline_ = std::move(*range);
    return out;
}

std::expected<void, core::Error> FoliageWindPass::ensure_output(VkDeviceSize bytes) {
    if (bytes <= output_capacity_) return {};
    // Growing frees the old buffer: safe, this pass's previous frame is
    // complete (one instance per frame slot, see the header).
    const VkDeviceSize capacity = std::max(kMinOutputBytes, std::bit_ceil(bytes));
    auto buffer = allocator_->create_buffer(
        capacity,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT, // tests read it back
        VMA_MEMORY_USAGE_AUTO, 0);
    if (!buffer) return fail(std::string("foliage wind buffer: ") + buffer.error().message);
    output_ = std::move(*buffer);
    output_address_ = rhi::buffer_device_address(device_->handle(), output_);
    output_capacity_ = capacity;
    return {};
}

std::expected<FoliageWindBinding, core::Error>
FoliageWindPass::add_runs_to_graph(rhi::RenderGraph& graph, const char* name, VkDeviceAddress records,
                                   rhi::ResourceHandle records_handle, std::uint32_t count,
                                   std::span<const FoliageWindDraw> draws, std::span<const FoliageWindRun> runs,
                                   const FoliageWindInput& input) {
    FoliageWindBinding binding;
    if (!input.enabled || !valid() || records == 0 || runs.empty() || draws.empty()) return binding;
    // Within the budget: whole runs, in order.
    std::uint64_t total = 0;
    std::size_t kept = 0;
    for (; kept < runs.size(); ++kept) {
        if (total + runs[kept].live > foliage_wind_max_gpu_records) break;
        total += runs[kept].live;
    }
    if (kept < runs.size() && !warned_budget_) {
        std::fprintf(stderr, "[warn] %s: bending records over the budget of %u stay still\n", name,
                     foliage_wind_max_gpu_records);
        warned_budget_ = true;
    }
    runs = runs.first(kept);
    if (runs.empty()) return binding;

    // Inputs: frame | draws | runs.
    const VkDeviceSize draws_bytes = draws.size_bytes();
    const VkDeviceSize runs_offset = (kDrawsOffset + draws_bytes + 15U) & ~VkDeviceSize{15U};
    std::vector<std::byte> bytes(runs_offset + runs.size_bytes());
    std::memcpy(bytes.data(), &input.frame, sizeof(FoliageWindFrame));
    std::memcpy(bytes.data() + kDrawsOffset, draws.data(), draws_bytes);
    std::memcpy(bytes.data() + runs_offset, runs.data(), runs.size_bytes());
    auto base = inputs_.upload_bytes(*device_, *allocator_, bytes.data(), bytes.size());
    if (!base) return std::unexpected(base.error());
    if (auto ok = ensure_output(VkDeviceSize{count} * sizeof(InstanceWind)); !ok) return std::unexpected(ok.error());

    constexpr std::uint32_t k_max_groups_x = 65535;
    FoliageWindPush push;
    push.frame = *base;
    push.instances = records;
    push.draws = *base + kDrawsOffset;
    push.runs = *base + runs_offset;
    push.out = output_address_;
    push.count = static_cast<std::uint32_t>(runs.size());
    push.groups_x = std::min(push.count, k_max_groups_x);
    binding.wind = output_address_;
    binding.draws = push.draws;
    binding.buffer = graph.import_buffer(name, output_.handle(), output_capacity_);
    const VkPipeline pipeline = range_pipeline_.handle();
    const VkPipelineLayout pipeline_layout = range_pipeline_.layout();
    auto pass = graph.add_pass(name, rhi::PassType::compute);
    if (records_handle.valid()) pass.reads(records_handle, rhi::ResourceUsage::buffer_read_compute);
    pass.writes(binding.buffer, rhi::ResourceUsage::buffer_write_compute)
        .execute([pipeline, pipeline_layout, push](rhi::PassContext& ctx) {
            VkCommandBuffer cmd = ctx.cmd();
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
            vkCmdPushConstants(cmd, pipeline_layout, kComputeStage, 0, sizeof(push), &push);
            vkCmdDispatch(cmd, push.groups_x, (push.count + push.groups_x - 1) / push.groups_x, 1);
        });
    return binding;
}

std::expected<FoliageWindBinding, core::Error>
FoliageWindPass::add_to_graph(rhi::RenderGraph& graph, const char* name,
                              const InstancedDrawList& list, VkDeviceAddress instances,
                              VkDeviceAddress motion, const FoliageWindInput& input) {
    FoliageWindBinding binding;
    if (!input.enabled || !valid() || instances == 0) return binding;
    FoliageWindLayout layout = foliage_wind_layout(list);
    binding.draw_index = std::move(layout.draw_index);
    if (layout.skipped > 0 && !warned_budget_) {
        std::fprintf(stderr,
                     "[warn] %s: %u bending instances over the budget of %u stay still\n", name,
                     layout.skipped, foliage_wind_max_instances);
        warned_budget_ = true;
    }
    if (layout.work.empty()) {
        binding.draw_index.assign(list.draws.size(), foliage_wind_none);
        return binding;
    }
    const auto count = static_cast<std::uint32_t>(layout.work.size());

    // Inputs: frame | draws | work items.
    const VkDeviceSize draws_bytes = layout.draws.size() * sizeof(FoliageWindDraw);
    const VkDeviceSize work_offset = kDrawsOffset + draws_bytes;
    const VkDeviceSize work_bytes = layout.work.size() * sizeof(FoliageWindWork);
    std::vector<std::byte> bytes(work_offset + work_bytes);
    std::memcpy(bytes.data(), &input.frame, sizeof(FoliageWindFrame));
    std::memcpy(bytes.data() + kDrawsOffset, layout.draws.data(), draws_bytes);
    std::memcpy(bytes.data() + work_offset, layout.work.data(), work_bytes);
    auto base = inputs_.upload_bytes(*device_, *allocator_, bytes.data(), bytes.size());
    if (!base) return std::unexpected(base.error());

    // Indexed by instance (records of instances without work stay unwritten
    // and unread).
    if (auto ok = ensure_output(list.instances.size() * sizeof(InstanceWind)); !ok) {
        return std::unexpected(ok.error());
    }

    FoliageWindPush push;
    push.frame = *base;
    push.instances = instances;
    push.motion = motion;
    push.has_motion = motion != 0 ? 1U : 0U;
    push.draws = *base + kDrawsOffset;
    push.work = *base + work_offset;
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
