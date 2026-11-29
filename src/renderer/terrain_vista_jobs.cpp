// TerrainVistaSynth's GPU jobs (R27.1): resources and command recording for
// the world pass, erosion blocks and tile compositions.

#include "terrain_vista_jobs.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

#include "engine/rhi/device.hpp"
#include "terrain_synth_layout.hpp"
#include "terrain_vista_layout.hpp"

namespace engine::renderer::vista_detail {

namespace {

using namespace terrain_vista;

constexpr VkShaderStageFlags kCompute = VK_SHADER_STAGE_COMPUTE_BIT;
constexpr std::uint32_t      kGroup = 8; // numthreads(8, 8, 1) in every vista shader

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

[[nodiscard]] std::uint32_t groups(std::uint32_t texels_per_side) {
    return (texels_per_side + kGroup - 1) / kGroup;
}

void dispatch(VkCommandBuffer cmd, const KernelSet& set, std::size_t kernel, const void* push,
              std::uint32_t side) {
    const rhi::ManagedPipeline& p = set.pipelines[kernel];
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.handle());
    if (set.push_bytes > 0) vkCmdPushConstants(cmd, p.layout(), kCompute, 0, set.push_bytes, push);
    vkCmdDispatch(cmd, groups(side), groups(side), 1);
}

void bind(VkCommandBuffer cmd, const KernelSet& set, const rhi::DescriptorBuffer& descriptor) {
    descriptor.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, set.pipelines.front().layout(), 0);
}

void barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
             VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) {
    VkMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    b.srcStageMask = src_stage;
    b.srcAccessMask = src_access;
    b.dstStageMask = dst_stage;
    b.dstAccessMask = dst_access;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void image_barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to,
                   VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                   VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access) {
    VkImageMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b.srcStageMask = src_stage;
    b.srcAccessMask = src_access;
    b.dstStageMask = dst_stage;
    b.dstAccessMask = dst_access;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

// Everything before it done, then the event (the host polls it).
void signal(VkCommandBuffer cmd, VkEvent event) {
    VkMemoryBarrier2 all{};
    all.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    all.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &all;
    vkCmdSetEvent2(cmd, event, &dep);
}

template <typename T>
[[nodiscard]] std::expected<rhi::GpuBuffer, core::Error> uniform(const Context& ctx, const T& value) {
    auto b = ctx.host(sizeof(T), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (!b) return b;
    std::memcpy(b->mapped(), &value, sizeof(T));
    if (auto f = b->flush(); !f) return std::unexpected(f.error());
    return b;
}

[[nodiscard]] VkDeviceAddress address(const Context& ctx, const rhi::GpuBuffer& b) {
    return rhi::buffer_device_address(ctx.device->handle(), b);
}

} // namespace

std::expected<KernelSet, core::Error>
create_kernel_set(const rhi::Device& device, const rhi::DescriptorBufferFunctions& fns,
                  rhi::PipelineCache& cache, const std::string& spv,
                  std::span<const rhi::BindingRequest> resources,
                  std::span<const char* const> entries, std::uint32_t push_bytes) {
    auto shader = cache.load(spv);
    if (!shader) return std::unexpected(shader.error());
    auto bindings = rhi::reflected_bindings((*shader)->reflection, resources, kCompute);
    if (!bindings) return fail(spv + ": " + bindings.error().message);
    KernelSet set;
    set.push_bytes = push_bytes;
    for (const auto& b : *bindings) set.slots.push_back(b.binding);
    auto layout = rhi::DescriptorSetLayout::create(device, fns, *bindings);
    if (!layout) return std::unexpected(layout.error());
    set.layout = std::move(*layout);
    const VkDescriptorSetLayout set_layout = set.layout.handle();
    const VkPushConstantRange push{kCompute, 0, push_bytes};
    for (const char* entry : entries) {
        rhi::ComputePipeline::CreateInfo info{};
        info.shader = *shader;
        info.entry = entry;
        info.set_layouts = {&set_layout, 1};
        if (push_bytes > 0) info.push_constants = {&push, 1};
        auto pipeline = cache.create_compute_pipeline(info);
        if (!pipeline) return std::unexpected(pipeline.error());
        set.pipelines.push_back(std::move(*pipeline));
    }
    return set;
}

std::expected<rhi::GpuBuffer, core::Error> Context::local(VkDeviceSize bytes,
                                                          VkBufferUsageFlags extra) const {
    return allocator->create_buffer(std::max<VkDeviceSize>(bytes, 16),
                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | extra,
                                    VMA_MEMORY_USAGE_AUTO);
}

std::expected<rhi::GpuBuffer, core::Error> Context::host(VkDeviceSize bytes,
                                                         VkBufferUsageFlags usage) const {
    return allocator->create_buffer(std::max<VkDeviceSize>(bytes, 16),
                                    usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                    VMA_MEMORY_USAGE_AUTO,
                                    VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                        VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

std::expected<rhi::GpuBuffer, core::Error> Context::readback(VkDeviceSize bytes) const {
    return allocator->create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO,
                                    VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                        VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

std::expected<VkEvent, core::Error> Context::event() const {
    VkEventCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_EVENT_CREATE_INFO;
    VkEvent e = VK_NULL_HANDLE;
    if (vkCreateEvent(device->handle(), &info, nullptr, &e) != VK_SUCCESS) {
        return fail("terrain vista: vkCreateEvent failed");
    }
    return e;
}

void compute_barrier(VkCommandBuffer cmd) {
    barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
}

std::expected<rhi::GpuBuffer, core::Error> permutation_buffer(const Context& ctx,
                                                              std::uint32_t seed) {
    auto b = ctx.host(512 * sizeof(std::uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!b) return b;
    const std::array<std::uint8_t, 256> table = terrain::noise_permutation(seed);
    auto* words = static_cast<std::uint32_t*>(b->mapped());
    for (std::size_t i = 0; i < 512; ++i) words[i] = table[i & 255U];
    if (auto f = b->flush(); !f) return std::unexpected(f.error());
    return b;
}

// --- World ------------------------------------------------------------------

WorldJob::~WorldJob() {
    if (done != VK_NULL_HANDLE) vkDestroyEvent(device, done, nullptr);
}

std::expected<void, core::Error> WorldJob::start(const Context& ctx,
                                                 const terrain::StreamPowerState& s) {
    res = s.resolution;
    const std::size_t n = texels();
    const VkDeviceSize scalar = n * sizeof(float);
    auto u = uniform(ctx, world_uniforms(params, res));
    if (!u) return std::unexpected(u.error());
    uniforms = std::move(*u);
    // Initial heights and the uplift mask go through a staging buffer into
    // device-local buffers on the first slice (record).
    auto st = ctx.host(2 * scalar, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto h = ctx.local(2 * scalar, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto a = ctx.local(2 * scalar, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto up = ctx.local(scalar, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    auto i = ctx.local(scalar);
    auto r = ctx.readback(2 * scalar);
    if (!st || !h || !a || !up || !i || !r) {
        return fail("terrain vista: world buffers could not be allocated");
    }
    staging = std::move(*st);
    height = std::move(*h);
    area = std::move(*a);
    uplift_buffer = std::move(*up);
    inv = std::move(*i);
    result = std::move(*r);
    std::memcpy(staging.mapped(), s.height.data(), scalar);
    std::memcpy(static_cast<char*>(staging.mapped()) + scalar, s.uplift.data(), scalar);
    if (auto f = staging.flush(); !f) return f;
    uplift = s.uplift;

    auto d = rhi::DescriptorBuffer::create(*ctx.device, *ctx.allocator, ctx.fns, ctx.world.layout);
    if (!d) return std::unexpected(d.error());
    descriptor = std::move(*d);
    descriptor.write_uniform_buffer(ctx.world.slots[rw_params], address(ctx, uniforms),
                                    sizeof(WorldUniforms));
    descriptor.write_storage_buffer(ctx.world.slots[rw_uplift], address(ctx, uplift_buffer), scalar);
    descriptor.write_storage_buffer(ctx.world.slots[rw_height], address(ctx, height), 2 * scalar);
    descriptor.write_storage_buffer(ctx.world.slots[rw_area], address(ctx, area), 2 * scalar);
    descriptor.write_storage_buffer(ctx.world.slots[rw_inv], address(ctx, inv), scalar);
    device = ctx.device->handle();
    auto e = ctx.event();
    if (!e) return std::unexpected(e.error());
    done = *e;
    cur = 0;
    next_step = 0;
    phase = Phase::simulating;
    return {};
}

std::expected<void, core::Error> WorldJob::upload_map(const Context& ctx) {
    const std::size_t n = static_cast<std::size_t>(map->resolution) * map->resolution;
    const VkDeviceSize bytes = n * 4 * sizeof(float);
    auto st = ctx.host(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto w = ctx.local(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (!st || !w) return fail("terrain vista: world map buffers could not be allocated");
    staging = std::move(*st);
    world = std::move(*w);
    auto* texels4 = static_cast<float*>(staging.mapped());
    for (std::size_t i = 0; i < n; ++i) {
        texels4[4 * i + 0] = map->height[i];
        texels4[4 * i + 1] = map->uplift[i];
        texels4[4 * i + 2] = map->drainage[i];
        texels4[4 * i + 3] = map->ridge[i];
    }
    if (auto f = staging.flush(); !f) return f;
    res = map->resolution;
    world_pending = true;
    phase = Phase::ready;
    // The simulation's buffers are done with.
    height = {};
    area = {};
    uplift_buffer = {};
    inv = {};
    result = {};
    return {};
}

void WorldJob::record_map_upload(VkCommandBuffer cmd) const {
    const VkBufferCopy all{0, 0, texels() * 4 * sizeof(float)};
    vkCmdCopyBuffer(cmd, staging.handle(), world.handle(), 1, &all);
    barrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
}

std::uint32_t WorldJob::advance(std::uint32_t c, std::uint32_t steps) {
    for (std::uint32_t s = 0; s < steps; ++s) {
        for (std::uint32_t sweep = 0; sweep < terrain::stream_power_drainage_sweeps; ++sweep) c ^= 1U;
        c ^= 2U;
    }
    return c;
}

void WorldJob::record(const Context& ctx, VkCommandBuffer cmd, std::uint32_t first,
                      std::uint32_t steps, std::uint32_t cur_at_start) const {
    const VkDeviceSize scalar = texels() * sizeof(float);
    if (first == 0) {
        // Heights into half 0, the mask, and area 1.0 (0x3F800000) in half 0.
        const VkBufferCopy heights{0, 0, scalar};
        const VkBufferCopy mask{scalar, 0, scalar};
        vkCmdCopyBuffer(cmd, staging.handle(), height.handle(), 1, &heights);
        vkCmdCopyBuffer(cmd, staging.handle(), uplift_buffer.handle(), 1, &mask);
        vkCmdFillBuffer(cmd, area.handle(), 0, scalar, 0x3F800000U);
        barrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    }
    bind(cmd, ctx.world, descriptor);
    std::uint32_t c = cur_at_start;
    WorldPush push;
    for (std::uint32_t s = 0; s < steps; ++s) {
        push.cur = c;
        dispatch(cmd, ctx.world, kw_flow, &push, res);
        compute_barrier(cmd);
        for (std::uint32_t sweep = 0; sweep < terrain::stream_power_drainage_sweeps; ++sweep) {
            push.cur = c;
            dispatch(cmd, ctx.world, kw_drainage, &push, res);
            compute_barrier(cmd);
            c ^= 1U;
        }
        push.cur = c;
        dispatch(cmd, ctx.world, kw_height, &push, res);
        compute_barrier(cmd);
        c ^= 2U;
    }
    if (first + steps < params.stream_power_steps) return;
    // Last slice: the current heights and areas -> the readback, then signal.
    barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    const VkBufferCopy heights{((c >> 1U) & 1U) * scalar, 0, scalar};
    const VkBufferCopy areas{(c & 1U) * scalar, scalar, scalar};
    vkCmdCopyBuffer(cmd, height.handle(), result.handle(), 1, &heights);
    vkCmdCopyBuffer(cmd, area.handle(), result.handle(), 1, &areas);
    barrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    signal(cmd, done);
}

void WorldJob::touches(std::vector<Touch>& out) const {
    const VkDeviceSize scalar = texels() * sizeof(float);
    out.push_back({height.handle(), 2 * scalar, true});
    out.push_back({area.handle(), 2 * scalar, true});
    out.push_back({uplift_buffer.handle(), scalar, true});
    out.push_back({inv.handle(), scalar, true});
}

// --- Erosion block ----------------------------------------------------------

std::uint64_t BlockJob::cost(std::uint32_t unit) const {
    const std::uint32_t talus_first = 1 + steps + 1; // after init, steps, relax_load
    if (!talus.empty() && unit >= talus_first && unit < talus_first + talus.size()) {
        const std::uint64_t r = talus[unit - talus_first].resolution;
        return r * r;
    }
    return texels();
}

std::expected<void, core::Error> BlockJob::start(const Context& ctx) {
    const std::size_t n = texels();
    const VkDeviceSize scalar = n * sizeof(float);
    const VkDeviceSize vector = n * 4 * sizeof(float);
    const float cell = params.tile_size_m / static_cast<float>(layout.tile_resolution - 1);

    // terrain_synth.slang's uniforms for the erosion kernels over the block.
    terrain_synth::SynthUniforms su;
    su.tile = glm::ivec4(0, 0, static_cast<std::int32_t>(layout.block_resolution), params.octaves);
    const terrain::GridErosionStep k = terrain::grid_erosion_step(params.grid, cell);
    su.step0 = glm::vec4(k.dt, k.rain_dt, k.pipe, k.area);
    su.step1 = glm::vec4(k.inv_area, k.cell, k.inv_cell, k.diagonal);
    su.step2 = glm::vec4(k.advect, k.erode_dt, k.deposit_dt, k.keep_water);
    su.step3 = glm::vec4(k.thermal, k.inv_max_depth, k.capacity, k.min_tilt);
    su.step4 = glm::vec4(k.talus, 0.0F, 0.0F, 0.0F);
    auto s_uniforms = uniform(ctx, su);
    if (!s_uniforms) return std::unexpected(s_uniforms.error());
    synth_uniforms = std::move(*s_uniforms);

    BlockUniforms bu;
    bu.shape = shape_uniforms(terrain::vista_shape(params, *world->map), world->res);
    bu.block = glm::ivec4(centre.x, centre.y, static_cast<std::int32_t>(layout.block_resolution),
                          layout.half);
    auto b_uniforms = uniform(ctx, bu);
    if (!b_uniforms) return std::unexpected(b_uniforms.error());
    block_uniforms = std::move(*b_uniforms);

    auto p = permutation_buffer(ctx, params.seed);
    if (!p) return std::unexpected(p.error());
    perm = std::move(*p);
    const VkDeviceSize relax_bytes = std::max<std::size_t>(pyramid.floats, 1) * sizeof(float);
    auto bh = ctx.local(scalar);
    auto bw = ctx.local(scalar);
    auto bs = ctx.local(2 * scalar);
    auto bf = ctx.local(vector);
    auto bv = ctx.local(vector);
    auto bo = ctx.local(16);
    auto br = ctx.local(relax_bytes);
    auto res_buf = ctx.local(n * 2 * sizeof(float));
    if (!bh || !bw || !bs || !bf || !bv || !bo || !br || !res_buf) {
        return fail("terrain vista: block buffers could not be allocated");
    }
    height = std::move(*bh);
    water = std::move(*bw);
    sediment = std::move(*bs);
    flux = std::move(*bf);
    flow = std::move(*bv);
    out = std::move(*bo);
    relax = std::move(*br);
    result = std::move(*res_buf);

    auto sd = rhi::DescriptorBuffer::create(*ctx.device, *ctx.allocator, ctx.fns, ctx.synth.layout);
    if (!sd) return std::unexpected(sd.error());
    synth_descriptor = std::move(*sd);
    using namespace terrain_synth;
    synth_descriptor.write_uniform_buffer(ctx.synth.slots[r_params], address(ctx, synth_uniforms),
                                          sizeof(SynthUniforms));
    const auto ss = [&](Resource r, const rhi::GpuBuffer& b, VkDeviceSize range) {
        synth_descriptor.write_storage_buffer(ctx.synth.slots[r], address(ctx, b), range);
    };
    ss(r_perm, perm, 512 * sizeof(std::uint32_t));
    ss(r_height, height, scalar);
    ss(r_water, water, scalar);
    ss(r_sediment, sediment, 2 * scalar);
    ss(r_flux, flux, vector);
    ss(r_flow, flow, vector);
    ss(r_out, out, 16);
    ss(r_relax, relax, relax_bytes);

    auto bd = rhi::DescriptorBuffer::create(*ctx.device, *ctx.allocator, ctx.fns, ctx.block.layout);
    if (!bd) return std::unexpected(bd.error());
    block_descriptor = std::move(*bd);
    block_descriptor.write_uniform_buffer(ctx.block.slots[rb_params], address(ctx, block_uniforms),
                                          sizeof(BlockUniforms));
    const auto bs2 = [&](BlockResource r, const rhi::GpuBuffer& b, VkDeviceSize range) {
        block_descriptor.write_storage_buffer(ctx.block.slots[r], address(ctx, b), range);
    };
    bs2(rb_perm, perm, 512 * sizeof(std::uint32_t));
    bs2(rb_world, world->world, world->texels() * 4 * sizeof(float));
    bs2(rb_height, height, scalar);
    bs2(rb_water, water, scalar);
    bs2(rb_sediment, sediment, 2 * scalar);
    bs2(rb_flux, flux, vector);
    bs2(rb_flow, flow, vector);
    bs2(rb_relax, relax, relax_bytes);
    bs2(rb_block, result, n * 2 * sizeof(float));
    next_unit = 0;
    phase = Phase::running;
    return {};
}

void BlockJob::record(const Context& ctx, VkCommandBuffer cmd, std::uint32_t first,
                      std::uint32_t count) const {
    using namespace terrain_synth;
    const std::uint32_t side = layout.block_resolution;
    const std::uint32_t settled = steps & 1U;
    const bool relaxes = !talus.empty();
    const std::uint32_t store_unit = units() - 1;
    enum class Bound : std::uint8_t { none, synth, block } bound = Bound::none;
    const auto use = [&](Bound b) {
        if (bound == b) return;
        if (b == Bound::synth) bind(cmd, ctx.synth, synth_descriptor);
        if (b == Bound::block) bind(cmd, ctx.block, block_descriptor);
        bound = b;
    };
    for (std::uint32_t u = first; u < first + count; ++u) {
        if (u == 0) {
            use(Bound::block);
            const BlockPush push{};
            dispatch(cmd, ctx.block, kb_init, &push, side);
            compute_barrier(cmd);
        } else if (u <= steps) {
            use(Bound::synth);
            SynthPush push;
            push.cur = (u - 1) & 1U;
            for (const Kernel kernel : {k_flux, k_water, k_apply, k_transport}) {
                dispatch(cmd, ctx.synth, kernel, &push, side);
                compute_barrier(cmd);
            }
        } else if (u == store_unit) {
            use(Bound::block);
            BlockPush push;
            push.cur = settled;
            push.eroded = steps > 0 ? 1U : 0U;
            push.relaxed = relaxes ? 1U : 0U;
            push.src = relaxes ? static_cast<std::uint32_t>(pyramid.levels[0].work) : 0U;
            dispatch(cmd, ctx.block, kb_store, &push, side);
            compute_barrier(cmd);
        } else if (u == steps + 1) { // relax_load: settle into level 0
            use(Bound::synth);
            SynthPush push;
            push.cur = settled;
            push.dst = static_cast<std::uint32_t>(pyramid.levels[0].work);
            dispatch(cmd, ctx.synth, k_relax_load, &push, side);
            compute_barrier(cmd);
        } else {
            use(Bound::synth);
            const terrain::TalusOp& op = talus[u - steps - 2];
            SynthPush push;
            push.res = op.resolution;
            push.src_res = op.src_resolution;
            push.src = static_cast<std::uint32_t>(op.src);
            push.dst = static_cast<std::uint32_t>(op.dst);
            push.orig = static_cast<std::uint32_t>(op.orig);
            push.limit_axis = op.limit_axis;
            push.limit_diagonal = op.limit_diagonal;
            const Kernel kernel = op.kind == terrain::TalusOpKind::restrict_level ? k_relax_restrict
                                  : op.kind == terrain::TalusOpKind::sweep      ? k_relax_sweep
                                                                                : k_relax_prolong;
            dispatch(cmd, ctx.synth, kernel, &push, op.resolution);
            compute_barrier(cmd);
        }
    }
}

void BlockJob::release_scratch() {
    synth_uniforms = {};
    block_uniforms = {};
    perm = {};
    height = {};
    water = {};
    sediment = {};
    flux = {};
    flow = {};
    out = {};
    relax = {};
}

void BlockJob::touches(std::vector<Touch>& out_touches) const {
    const std::size_t n = texels();
    const VkDeviceSize scalar = n * sizeof(float);
    out_touches.push_back({height.handle(), scalar, true});
    out_touches.push_back({water.handle(), scalar, true});
    out_touches.push_back({sediment.handle(), 2 * scalar, true});
    out_touches.push_back({flux.handle(), 4 * scalar, true});
    out_touches.push_back({flow.handle(), 4 * scalar, true});
    out_touches.push_back({relax.handle(), std::max<std::size_t>(pyramid.floats, 1) * sizeof(float), true});
    out_touches.push_back({result.handle(), 2 * scalar, true});
}

// --- Tile composition -------------------------------------------------------

ComposeJob::~ComposeJob() {
    if (done != VK_NULL_HANDLE) vkDestroyEvent(device, done, nullptr);
}

std::expected<void, core::Error> ComposeJob::start(const Context& ctx) {
    const std::size_t n = texels();
    const terrain::VistaShape shape = terrain::vista_shape(params, *world->map);
    auto u = uniform(ctx, compose_uniforms(params, shape, world->res));
    if (!u) return std::unexpected(u.error());
    uniforms = std::move(*u);
    auto p = permutation_buffer(ctx, params.seed);
    if (!p) return std::unexpected(p.error());
    perm = std::move(*p);
    auto h = ctx.local(n * sizeof(float), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto f = ctx.local(n * 2 * sizeof(std::uint32_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto r = ctx.readback(n * 3 * sizeof(float));
    if (!h || !f || !r) return fail("terrain vista: tile buffers could not be allocated");
    height = std::move(*h);
    fields = std::move(*f);
    readback = std::move(*r);
    const VkExtent2D extent{res(), res()};
    constexpr VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    auto img = ctx.allocator->create_image(VK_FORMAT_R32_SFLOAT, extent, usage);
    if (!img) return std::unexpected(img.error());
    image = std::move(*img);
    auto fimg = ctx.allocator->create_image(VK_FORMAT_R16G16B16A16_UNORM, extent, usage);
    if (!fimg) return std::unexpected(fimg.error());
    fields_image = std::move(*fimg);

    auto d = rhi::DescriptorBuffer::create(*ctx.device, *ctx.allocator, ctx.fns, ctx.compose.layout);
    if (!d) return std::unexpected(d.error());
    descriptor = std::move(*d);
    descriptor.write_uniform_buffer(ctx.compose.slots[rc_params], address(ctx, uniforms),
                                    sizeof(ComposeUniforms));
    descriptor.write_storage_buffer(ctx.compose.slots[rc_perm], address(ctx, perm),
                                    512 * sizeof(std::uint32_t));
    descriptor.write_storage_buffer(ctx.compose.slots[rc_world], address(ctx, world->world),
                                    world->texels() * 4 * sizeof(float));
    for (std::size_t b = 0; b < 4; ++b) {
        descriptor.write_storage_buffer(ctx.compose.slots[rc_block0 + b],
                                        address(ctx, blocks[b]->result),
                                        blocks[b]->texels() * 2 * sizeof(float));
    }
    descriptor.write_storage_buffer(ctx.compose.slots[rc_height], address(ctx, height),
                                    n * sizeof(float));
    descriptor.write_storage_buffer(ctx.compose.slots[rc_fields], address(ctx, fields),
                                    n * 2 * sizeof(std::uint32_t));
    device = ctx.device->handle();
    auto e = ctx.event();
    if (!e) return std::unexpected(e.error());
    done = *e;
    return {};
}

void ComposeJob::record(const Context& ctx, VkCommandBuffer cmd) const {
    bind(cmd, ctx.compose, descriptor);
    dispatch(cmd, ctx.compose, 0, nullptr, res());
    barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    for (const rhi::GpuImage* img : {&image, &fields_image}) {
        image_barrier(cmd, img->handle(), VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                      VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    }
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {res(), res(), 1};
    vkCmdCopyBufferToImage(cmd, height.handle(), image.handle(),
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    vkCmdCopyBufferToImage(cmd, fields.handle(), fields_image.handle(),
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    for (const rhi::GpuImage* img : {&image, &fields_image}) {
        image_barrier(cmd, img->handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    const VkDeviceSize scalar = texels() * sizeof(float);
    const VkBufferCopy heights{0, 0, scalar};
    const VkBufferCopy packed{0, scalar, 2 * scalar};
    vkCmdCopyBuffer(cmd, height.handle(), readback.handle(), 1, &heights);
    vkCmdCopyBuffer(cmd, fields.handle(), readback.handle(), 1, &packed);
    barrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    signal(cmd, done);
}

void ComposeJob::touches(std::vector<Touch>& out) const {
    for (const auto& b : blocks) out.push_back({b->result.handle(), b->texels() * 2 * sizeof(float), false});
}

} // namespace engine::renderer::vista_detail
