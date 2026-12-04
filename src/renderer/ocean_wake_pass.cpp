// OceanWakePass — see include/engine/renderer/ocean_wake_pass.hpp.

#include "engine/renderer/ocean_wake_pass.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include "compute_kernel.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

constexpr std::array<rhi::BindingRequest, 6> k_wake_resources{{
    {"g_segments", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_bodies", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_tiles", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_tile_bodies", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_previous", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
    {"g_foam", VK_DESCRIPTOR_TYPE_STORAGE_IMAGE},
}};

// Below this bound every texel rounds to no visible foam: stop dispatching.
constexpr float k_empty_bound = 1.0F / 1024.0F;

constexpr VkDeviceSize k_segment_bytes = VkDeviceSize{water::k_wake_max_segments} * sizeof(water::WakeSegmentGpu);
constexpr VkDeviceSize k_body_bytes = VkDeviceSize{water::k_wake_max_bodies} * sizeof(water::WakeBodyGpu);

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{"ocean wake: " + std::move(what)});
}

struct MapImage {
    rhi::GpuImage  image;
    rhi::ImageView view;
    VkImageLayout  layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

std::expected<rhi::GpuBuffer, core::Error> make_upload(rhi::GpuAllocator& allocator, VkDeviceSize bytes) {
    return allocator.create_buffer(bytes,
                                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                   VMA_MEMORY_USAGE_AUTO,
                                   VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                       VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

} // namespace

struct OceanWakePass::Resources {
    std::array<MapImage, 2> maps;
};

struct OceanWakePass::Slot {
    rhi::DescriptorBuffer set;
    rhi::GpuBuffer        segments;
    rhi::GpuBuffer        bodies;
    rhi::GpuBuffer        tiles;       // uvec2 per tile
    rhi::GpuBuffer        tile_bodies; // every hull in every tile, at most
};

OceanWakePass::OceanWakePass() = default;
OceanWakePass::OceanWakePass(OceanWakePass&&) noexcept = default;
OceanWakePass& OceanWakePass::operator=(OceanWakePass&&) noexcept = default;
OceanWakePass::~OceanWakePass() = default;

std::expected<OceanWakePass, core::Error>
OceanWakePass::create(const rhi::Device& device, rhi::GpuAllocator& allocator, rhi::PipelineCache& cache,
                      const std::string& cooked_shader_dir, std::uint32_t resolution) {
    if (resolution == 0 || resolution > 4096) return fail("resolution must be in 1..4096");
    OceanWakePass out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.resolution_ = resolution;
    out.db_fns_ = std::make_unique<rhi::DescriptorBufferFunctions>(
        rhi::DescriptorBufferFunctions::load(device.handle()));
    auto kernel = detail::build_compute_kernel(device, *out.db_fns_, cache, cooked_shader_dir, "ocean_wake",
                                               k_wake_resources, sizeof(OceanWakeGpu), "ocean_wake");
    if (!kernel) return std::unexpected(kernel.error());
    out.kernel_ = std::make_unique<detail::ComputeKernel>(std::move(*kernel));
    out.resources_ = std::make_unique<Resources>();
    for (MapImage& m : out.resources_->maps) {
        auto image = allocator.create_image(ocean_wake_format, {resolution, resolution},
                                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        if (!image) return std::unexpected(image.error());
        m.image = std::move(*image);
        auto view = rhi::create_image_view(device.handle(), m.image.handle(), ocean_wake_format,
                                           VK_IMAGE_ASPECT_COLOR_BIT);
        if (!view) return std::unexpected(view.error());
        m.view = std::move(*view);
    }
    const std::uint32_t per_side = (resolution + water::k_wake_tile - 1) / water::k_wake_tile;
    const VkDeviceSize tile_count = VkDeviceSize{per_side} * per_side;
    for (auto& slot : out.slots_) {
        slot = std::make_unique<Slot>();
        auto set = detail::make_descriptor(device, allocator, *out.db_fns_, *out.kernel_);
        if (!set) return std::unexpected(set.error());
        slot->set = std::move(*set);
        auto segments = make_upload(allocator, k_segment_bytes);
        if (!segments) return std::unexpected(segments.error());
        slot->segments = std::move(*segments);
        auto bodies = make_upload(allocator, k_body_bytes);
        if (!bodies) return std::unexpected(bodies.error());
        slot->bodies = std::move(*bodies);
        auto tiles = make_upload(allocator, tile_count * sizeof(glm::uvec2));
        if (!tiles) return std::unexpected(tiles.error());
        slot->tiles = std::move(*tiles);
        auto tile_bodies = make_upload(allocator, tile_count * water::k_wake_max_bodies * sizeof(std::uint32_t));
        if (!tile_bodies) return std::unexpected(tile_bodies.error());
        slot->tile_bodies = std::move(*tile_bodies);
    }
    return out;
}

std::expected<std::optional<OceanWakeOutput>, core::Error>
OceanWakePass::add_to_graph(rhi::RenderGraph& graph, const OceanWakeInputs& in) {
    if (!valid()) return fail("pass not created");
    const bool stamping = in.stamps != nullptr && !in.stamps->empty();
    const float decay = std::clamp(in.decay, 0.0F, 1.0F);
    // Nothing to keep: the map decayed away and nothing stamps it.
    if (!stamping && (!has_map_ || bound_ * decay < k_empty_bound)) {
        has_map_ = false;
        bound_ = 0.0F;
        return std::optional<OceanWakeOutput>{};
    }
    Slot& slot = *slots_[slot_index_];
    slot_index_ = (slot_index_ + 1) % k_ocean_descriptor_slots;
    const std::uint32_t n = resolution_;

    // This frame's stamps into the slot's upload buffers (the slot's last
    // graph finished k_ocean_descriptor_slots frames ago).
    const glm::ivec2 origin = water::wake_foam_origin(in.camera_xz, n);
    const std::size_t segments = stamping ? in.stamps->segments.size() : 0;
    const std::size_t bodies = stamping ? in.stamps->bodies.size() : 0;
    if (segments > 0) {
        water::bin_wake_bodies(*in.stamps, origin, n, water::k_wake_tile, tiles_);
        std::memcpy(slot.segments.mapped(), in.stamps->segments.data(),
                    segments * sizeof(water::WakeSegmentGpu));
        std::memcpy(slot.bodies.mapped(), in.stamps->bodies.data(), bodies * sizeof(water::WakeBodyGpu));
        std::memcpy(slot.tiles.mapped(), tiles_.ranges.data(), tiles_.ranges.size() * sizeof(glm::uvec2));
        if (!tiles_.bodies.empty()) {
            std::memcpy(slot.tile_bodies.mapped(), tiles_.bodies.data(),
                        tiles_.bodies.size() * sizeof(std::uint32_t));
        }
        if (auto f = slot.segments.flush(); !f) return std::unexpected(f.error());
        if (auto f = slot.bodies.flush(); !f) return std::unexpected(f.error());
        if (auto f = slot.tiles.flush(); !f) return std::unexpected(f.error());
        if (auto f = slot.tile_bodies.flush(); !f) return std::unexpected(f.error());
    }

    OceanWakeGpu push;
    // Without a map, last frame's window is out of reach: the map starts clear.
    const glm::ivec2 shift = has_map_ ? origin - origin_ : glm::ivec2(static_cast<int>(n));
    push.window = glm::ivec4(origin, glm::clamp(shift, glm::ivec2(-static_cast<int>(n)), glm::ivec2(static_cast<int>(n))));
    push.info = glm::uvec4(n, (n + water::k_wake_tile - 1) / water::k_wake_tile, water::k_wake_tile,
                           segments > 0 ? 1U : 0U);
    push.params = glm::vec4(water::k_wake_foam_texel_m, decay, 0.0F, 0.0F);

    const std::uint32_t previous = current_;
    const std::uint32_t next = 1U - current_;
    MapImage& prev_map = resources_->maps[previous];
    MapImage& next_map = resources_->maps[next];
    constexpr VkPipelineStageFlags2 k_any = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    const rhi::ResourceHandle prev_handle = graph.import_image(
        "ocean_wake_previous", prev_map.image.handle(), prev_map.view.handle(), ocean_wake_format, {n, n},
        prev_map.layout, VK_IMAGE_LAYOUT_GENERAL, prev_map.layout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_2_NONE : k_any,
        0);
    prev_map.layout = VK_IMAGE_LAYOUT_GENERAL;
    const rhi::ResourceHandle next_handle = graph.import_image(
        "ocean_wake_foam", next_map.image.handle(), next_map.view.handle(), ocean_wake_format, {n, n},
        next_map.layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        next_map.layout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_2_NONE : k_any, 0);
    next_map.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    rhi::DescriptorBuffer& set = slot.set;
    set.write_storage_buffer(kernel_->slots[0], rhi::buffer_device_address(device_->handle(), slot.segments),
                             slot.segments.size());
    set.write_storage_buffer(kernel_->slots[1], rhi::buffer_device_address(device_->handle(), slot.bodies),
                             slot.bodies.size());
    set.write_storage_buffer(kernel_->slots[2], rhi::buffer_device_address(device_->handle(), slot.tiles),
                             slot.tiles.size());
    set.write_storage_buffer(kernel_->slots[3], rhi::buffer_device_address(device_->handle(), slot.tile_bodies),
                             slot.tile_bodies.size());
    set.write_storage_image(kernel_->slots[4], prev_map.view.handle(), VK_IMAGE_LAYOUT_GENERAL);
    set.write_storage_image(kernel_->slots[5], next_map.view.handle(), VK_IMAGE_LAYOUT_GENERAL);
    (void)graph.add_pass("ocean_wake", rhi::PassType::compute)
        .reads(prev_handle, rhi::ResourceUsage::storage_read)
        .writes(next_handle, rhi::ResourceUsage::storage_write)
        .execute([this, push, set_ptr = &set, n](rhi::PassContext& ctx) {
            kernel_->dispatch(ctx.cmd(), *set_ptr, &push, detail::groups_of(n), detail::groups_of(n), 1);
        });

    bound_ = stamping ? 1.0F : bound_ * decay; // intensities are at most 1
    has_map_ = true;
    origin_ = origin;
    current_ = next;
    OceanWakeOutput out;
    out.foam = next_handle;
    out.view = next_map.view.handle();
    out.origin = origin;
    out.resolution = n;
    return std::optional<OceanWakeOutput>{out};
}

void OceanWakePass::reset() {
    has_map_ = false;
    bound_ = 0.0F;
}

VkImage OceanWakePass::current_image() const {
    return resources_ ? resources_->maps[current_].image.handle() : VK_NULL_HANDLE;
}

} // namespace engine::renderer
