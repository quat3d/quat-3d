// InstanceCuller — see include/engine/renderer/instance_cull_pass.hpp.

#include "engine/renderer/instance_cull_pass.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

#include "compute_kernel.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/pipeline_cache.hpp"

namespace engine::renderer {

namespace {

[[nodiscard]] std::unexpected<core::Error> fail(std::string what) {
    return std::unexpected(core::Error{std::move(what)});
}

// instance_cull.slang's resources by name (slots from reflection).
enum Slot : std::uint8_t {
    s_params, s_instances, s_gpu_instances, s_draws, s_chunks, s_cascades, s_submeshes,
    s_counts, s_offsets, s_chunk_counts, s_decisions, s_history, s_visible, s_commands, s_draw_counts, s_count
};
constexpr std::array<rhi::BindingRequest, s_count> kResources{{
    {"g_params", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
    {"g_instances", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_gpu_instances", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_draws", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_chunks", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_cascades", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_submeshes", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_counts", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_offsets", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_chunk_counts", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_decisions", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_history", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_visible", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_commands", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    {"g_draw_counts", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
}};
// Per (view, draw): one counter / offset per bucket, two draw counts.
constexpr std::uint32_t kHalves = 2;
// Per (view, instance): two decision entries (bucket | fade, rank in the chunk) as uint4.
constexpr VkDeviceSize kDecisionBytes = 16;

constexpr std::uint32_t kCommandStride = sizeof(VkDrawIndexedIndirectCommand);
static_assert(kCommandStride == 20, "instance_cull.slang writes 5 uints per command");
// Smallest allocation, so small frames never reallocate (and no range is 0).
constexpr VkDeviceSize kMinBytes = 4096;
// Dispatch width before chunks fold into the y dimension.
constexpr std::uint32_t kMaxGroupsX = 65535;

[[nodiscard]] glm::vec4 local_sphere(const asset::Aabb& b) {
    return {(b.min + b.max) * 0.5F, glm::length(b.max - b.min) * 0.5F};
}

} // namespace

std::expected<InstanceCuller, core::Error>
InstanceCuller::create(const rhi::Device& device, rhi::GpuAllocator& allocator,
                       rhi::PipelineCache& cache, const std::string& cooked_shader_dir) {
    InstanceCuller out;
    out.device_ = &device;
    out.allocator_ = &allocator;
    out.kernels_ = std::make_unique<Kernels>();
    Kernels& ks = *out.kernels_;
    ks.fns = rhi::DescriptorBufferFunctions::load(device.handle());
    if (!ks.fns.valid()) return fail("instance cull: descriptor buffer functions unavailable");
    const rhi::Device::IndirectCaps caps = device.indirect_caps();
    out.indirect_ = caps.first_instance;
    out.multi_draw_ = caps.multi_draw;
    out.draw_count_ = caps.count && caps.multi_draw;

    for (auto [kernel, entry] : {std::pair{&ks.cull, "compute_main"},
                                 std::pair{&ks.scan, "scan_main"},
                                 std::pair{&ks.finalize, "finalize_main"},
                                 std::pair{&ks.scatter, "scatter_main"}}) {
        auto k = detail::build_compute_kernel(device, ks.fns, cache, cooked_shader_dir,
                                              "instance_cull", kResources, 0, "instance cull",
                                              entry);
        if (!k) return std::unexpected(k.error());
        out.slots_ = k->slots;
        kernel->layout = std::move(k->layout);
        kernel->pipeline = std::move(k->pipeline);
        // Created after the layout reached its final (heap) address.
        auto set = rhi::DescriptorBuffer::create(device, allocator, ks.fns, kernel->layout);
        if (!set) return std::unexpected(set.error());
        kernel->set = std::move(*set);
    }
    if (auto r = out.ensure(out.params_, sizeof(CullParamsGpu), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                            true);
        !r) {
        return std::unexpected(r.error());
    }
    if (auto r = out.ensure(out.no_cascades_, sizeof(GpuCascades), 0, true); !r) {
        return std::unexpected(r.error());
    }
    std::memset(out.no_cascades_.mapped(), 0, sizeof(GpuCascades));
    if (auto f = out.no_cascades_.flush(); !f) return std::unexpected(f.error());
    // Never written: with no history the kernel reads no word (lod_info.x 0).
    if (auto r = out.ensure(out.no_history_, 16, 0, true); !r) return std::unexpected(r.error());
    // Bound for an absent instance array (a list with only CPU or only GPU
    // draws): no chunk reads it.
    if (auto r = out.ensure(out.no_instances_, sizeof(InstanceData), 0, true); !r) {
        return std::unexpected(r.error());
    }
    return out;
}

std::expected<void, core::Error> InstanceCuller::ensure(rhi::GpuBuffer& buffer, VkDeviceSize bytes,
                                                        VkBufferUsageFlags usage, bool host) {
    if (buffer.handle() != VK_NULL_HANDLE && buffer.size() >= bytes) return {};
    // Growing frees the old buffer: safe, the frame slot's previous frame is
    // complete (see the header).
    const VkDeviceSize capacity = std::max(kMinBytes, std::bit_ceil(bytes));
    // TRANSFER_SRC: tests and tools read the outputs back.
    const VkBufferUsageFlags all = usage | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                   VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                   (host ? 0U : VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto created = host ? allocator_->create_buffer(
                              capacity, all, VMA_MEMORY_USAGE_AUTO,
                              VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                  VMA_ALLOCATION_CREATE_MAPPED_BIT)
                        : allocator_->create_buffer(capacity, all,
                                                    VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE);
    if (!created) return std::unexpected(created.error());
    buffer = std::move(*created);
    return {};
}

std::expected<void, core::Error> InstanceCuller::upload_inputs(const InstancedDrawList& list,
                                                               const InstanceCullInput& in) {
    std::vector<CullDrawGpu> draws;
    std::vector<CullChunkGpu> chunks;
    std::vector<glm::uvec2> submeshes;
    draws.reserve(list.draws.size());
    records_.clear();
    records_.reserve(list.draws.size());
    for (std::size_t i = 0; i < list.draws.size(); ++i) {
        const InstancedDraw& d = list.draws[i];
        CullDrawGpu g;
        DrawRecord r;
        const bool valid = d.mesh != nullptr && d.mesh->valid() && d.instance_count > 0 &&
                           instanced_draw_in_range(list, d);
        if (valid) {
            const auto sub_count = static_cast<std::uint32_t>(d.mesh->submeshes.size());
            const std::uint32_t levels = std::clamp(d.mesh->lod_count, 1U, max_instance_lods);
            const asset::Aabb& b = d.bounds ? *d.bounds : d.mesh->bounds;
            g.local_sphere = local_sphere(b);
            g.first_instance = d.first_instance;
            g.instance_count = d.instance_count;
            // Ranges are listed per (level, submesh); each view has twice
            // as many commands (the solid half, then the fading half).
            g.first_command = 2 * static_cast<std::uint32_t>(submeshes.size());
            g.command_count = 2 * levels * sub_count;
            g.shadow_distance = std::max(d.shadow_distance, 0.0F);
            g.lod_bias = std::isfinite(d.lod_bias) ? std::clamp(d.lod_bias, -8.0F, 8.0F) : 0.0F;
            g.lod_count = levels;
            // Skinned vertices leave the bind-pose bounds (morphed ones come
            // with their own); a mesh without bounds (an all-zero Aabb, never
            // computed) cannot be culled.
            if ((d.skinned_vertices != VK_NULL_HANDLE && !d.bounds) || b.min == b.max) {
                g.flags |= cull_draw_never_cull;
            }
            for (std::uint32_t lod = 0; lod < levels; ++lod) {
                for (std::uint32_t k = 0; k < sub_count; ++k) {
                    const asset::SubMeshLod range = d.mesh->lod_range(lod, k);
                    submeshes.emplace_back(range.index_count, range.index_offset);
                }
            }
            g.first_chunk = static_cast<std::uint32_t>(chunks.size());
            const bool gpu = d.source == InstanceSource::gpu;
            g.source = gpu ? cull_source_gpu : cull_source_list;
            append_cull_chunks(static_cast<std::uint32_t>(i), d.first_instance, d.instance_count,
                               gpu ? std::span<const InstanceRun>(list.runs).subspan(d.first_run, d.run_count)
                                   : std::span<const InstanceRun>{},
                               chunks);
            g.chunk_count = static_cast<std::uint32_t>(chunks.size()) - g.first_chunk;
            r = {g.first_command, g.command_count, g.first_instance, g.instance_count, levels,
                 levels > 1 || g.shadow_distance > 0.0F};
        }
        draws.push_back(g);
        records_.push_back(r);
    }
    view_count_ = static_cast<std::uint32_t>(std::min<std::size_t>(in.views.size(), max_cull_views));
    draw_count_total_ = static_cast<std::uint32_t>(draws.size());
    command_count_ = 2 * static_cast<std::uint32_t>(submeshes.size());
    instance_count_ = static_cast<std::uint32_t>(list.slot_count());
    list_instances_ = static_cast<std::uint32_t>(list.instances.size());
    gpu_ = list.gpu;
    chunk_count_ = static_cast<std::uint32_t>(chunks.size());
    groups_x_ = std::min(chunk_count_, kMaxGroupsX);

    const auto put = [this](rhi::GpuBuffer& buffer, const void* data, VkDeviceSize bytes,
                            VkBufferUsageFlags usage) -> std::expected<void, core::Error> {
        if (auto r = ensure(buffer, bytes, usage, true); !r) return r;
        if (bytes == 0) return {};
        std::memcpy(buffer.mapped(), data, bytes);
        return buffer.flush(0, bytes);
    };
    if (auto r = put(draws_, draws.data(), draws.size() * sizeof(CullDrawGpu), 0); !r) return r;
    if (auto r = put(chunks_, chunks.data(), chunks.size() * sizeof(CullChunkGpu), 0); !r) return r;
    if (auto r = put(submeshes_, submeshes.data(), submeshes.size() * sizeof(glm::uvec2), 0); !r) {
        return r;
    }

    CullParamsGpu p;
    p.camera = glm::vec4(in.camera, 1.0F);
    p.view_count = view_count_;
    p.chunk_count = chunk_count_;
    p.draw_count = draw_count_total_;
    p.command_count = command_count_;
    p.instance_count = instance_count_;
    p.groups_x = std::max(groups_x_, 1U);
    if (in.receiver != nullptr) {
        p.has_receiver = 1;
        p.receiver_sides = in.receiver->sides;
        p.receiver_depth = in.receiver->depth;
        p.receiver_margin_texels = in.receiver->margin_texels;
    }
    for (std::uint32_t v = 0; v < view_count_; ++v) {
        // The direct fallback draws every instance: its lists must be full.
        p.views[v] = indirect_ ? in.views[v] : keep_all_cull_view();
    }
    CullLodInput lod = in.lod;
    if (history_frame_ != 0) lod.frame = history_frame_;
    set_cull_lod_params(p, lod, history_slots_);
    // With a draw count the commands past it are never read: skip zeroing.
    p.lod_params.z = draw_count_ ? 0.0F : 1.0F;
    if (auto r = put(params_, &p, sizeof(p), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT); !r) return r;

    // GPU-written outputs, one block per view.
    const VkDeviceSize views = std::max(view_count_, 1U);
    const VkDeviceSize per_draw = views * draw_count_total_ * sizeof(std::uint32_t);
    if (auto r = ensure(counts_, per_draw * lod_bucket_count, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        false);
        !r) {
        return r;
    }
    if (auto r = ensure(offsets_, per_draw * lod_bucket_count, 0, false); !r) return r;
    if (auto r = ensure(chunk_counts_,
                        VkDeviceSize{chunk_count_} * views * lod_bucket_count * sizeof(std::uint32_t),
                        0, false);
        !r) {
        return r;
    }
    if (auto r = ensure(draw_counts_, per_draw * kHalves, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                        false);
        !r) {
        return r;
    }
    if (auto r = ensure(decisions_, views * instance_count_ * kDecisionBytes, 0, false); !r) {
        return r;
    }
    if (auto r = ensure(commands_, views * command_count_ * kCommandStride,
                        VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, false);
        !r) {
        return r;
    }
    if (auto r = ensure(visible_, views * 2 * instance_count_ * sizeof(VisibleInstanceGpu), 0,
                        false);
        !r) {
        return r;
    }
    visible_address_ = rhi::buffer_device_address(device_->handle(), visible_);
    return {};
}

void InstanceCuller::write_sets(const InstanceCullInput& in, VkDeviceAddress history,
                                VkDeviceSize history_bytes) {
    const VkDevice vk = device_->handle();
    const auto whole = [vk](const rhi::GpuBuffer& b) {
        return std::pair{rhi::buffer_device_address(vk, b), b.size()};
    };
    const VkDeviceSize instance_bytes = VkDeviceSize{list_instances_} * sizeof(InstanceData);
    for (Kernel* k : {&kernels_->cull, &kernels_->scan, &kernels_->finalize, &kernels_->scatter}) {
        rhi::DescriptorBuffer& set = k->set;
        set.write_uniform_buffer(slots_[s_params], whole(params_).first, sizeof(CullParamsGpu));
        if (in.instances != 0 && instance_bytes > 0) {
            set.write_storage_buffer(slots_[s_instances], in.instances, instance_bytes);
        } else {
            set.write_storage_buffer(slots_[s_instances], whole(no_instances_).first, sizeof(InstanceData));
        }
        if (gpu_.valid() && gpu_.bytes >= sizeof(InstanceData)) {
            set.write_storage_buffer(slots_[s_gpu_instances], gpu_.address, gpu_.bytes);
        } else {
            set.write_storage_buffer(slots_[s_gpu_instances], whole(no_instances_).first,
                                     sizeof(InstanceData));
        }
        for (auto [slot, buffer] : {std::pair{s_draws, &draws_}, std::pair{s_chunks, &chunks_},
                                    std::pair{s_submeshes, &submeshes_},
                                    std::pair{s_counts, &counts_}, std::pair{s_offsets, &offsets_},
                                    std::pair{s_chunk_counts, &chunk_counts_},
                                    std::pair{s_decisions, &decisions_},
                                    std::pair{s_visible, &visible_},
                                    std::pair{s_commands, &commands_},
                                    std::pair{s_draw_counts, &draw_counts_}}) {
            const auto [address, size] = whole(*buffer);
            set.write_storage_buffer(slots_[slot], address, size);
        }
        if (history != 0) {
            set.write_storage_buffer(slots_[s_history], history, history_bytes);
        } else {
            set.write_storage_buffer(slots_[s_history], whole(no_history_).first, 16);
        }
        if (in.cascades_address != 0) {
            set.write_storage_buffer(slots_[s_cascades], in.cascades_address, sizeof(GpuCascades));
        } else {
            set.write_storage_buffer(slots_[s_cascades], whole(no_cascades_).first,
                                     sizeof(GpuCascades));
        }
    }
}

std::expected<void, core::Error> InstanceCuller::add_to_graph(rhi::RenderGraph& graph,
                                                              const InstancedDrawList& list,
                                                              const InstanceCullInput& in) {
    if (device_ == nullptr) return fail("instance cull: not created");
    if (in.views.size() > max_cull_views) return fail("instance cull: too many views");
    if (!list.instances.empty() && in.instances == 0) {
        return fail("instance cull: the instance array is not uploaded");
    }
    // The LOD history continues every frame (whether or not anything is
    // drawn), so a frame without instances still advances its counter.
    InstanceLodHistory::Frame history{};
    if (in.history != nullptr && indirect_ && in.lod_slots > 0 && !in.views.empty()) {
        auto f = in.history->begin_frame(graph, in.lod_slots,
                                         static_cast<std::uint32_t>(in.views.size()));
        if (!f) return std::unexpected(f.error());
        history = *f;
    }
    history_frame_ = history.frame;
    history_slots_ = history.buffer.valid() ? history.slots : 0;
    if (auto r = upload_inputs(list, in); !r) return r;
    h_counts_ = h_offsets_ = h_chunk_counts_ = h_decisions_ = h_visible_ = h_commands_ = h_draw_counts_ =
        rhi::ResourceHandle{};
    h_history_ = history_slots_ != 0 ? history.buffer : rhi::ResourceHandle{};
    if (view_count_ == 0 || chunk_count_ == 0) return {};
    write_sets(in, history_slots_ != 0 ? history.address : 0, history.bytes);

    h_chunk_counts_ =
        graph.import_buffer("cull_chunk_counts", chunk_counts_.handle(), chunk_counts_.size());
    h_counts_ = graph.import_buffer("cull_counts", counts_.handle(), counts_.size());
    h_offsets_ = graph.import_buffer("cull_offsets", offsets_.handle(), offsets_.size());
    h_decisions_ = graph.import_buffer("cull_decisions", decisions_.handle(), decisions_.size());
    h_visible_ = graph.import_buffer("cull_visible", visible_.handle(), visible_.size());
    h_commands_ = graph.import_buffer("cull_commands", commands_.handle(), commands_.size());
    h_draw_counts_ =
        graph.import_buffer("cull_draw_counts", draw_counts_.handle(), draw_counts_.size());

    const rhi::ResourceHandle counts = h_counts_;
    const VkDeviceSize count_bytes = VkDeviceSize{view_count_} * draw_count_total_ *
                                     lod_bucket_count * sizeof(std::uint32_t);
    (void)graph.add_pass("instance_cull_reset", rhi::PassType::transfer)
        .writes(counts, rhi::ResourceUsage::transfer_dst)
        .execute([counts, count_bytes](rhi::PassContext& ctx) {
            vkCmdFillBuffer(ctx.cmd(), ctx.resolve(counts).buffer, 0, count_bytes, 0);
        });

    const auto dispatch_chunks = [this](rhi::PassContext& ctx, const Kernel& k) {
        const std::uint32_t gy = (chunk_count_ + groups_x_ - 1) / groups_x_;
        const VkCommandBuffer cmd = ctx.cmd();
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, k.pipeline.handle());
        k.set.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, k.pipeline.layout(), 0);
        vkCmdDispatch(cmd, groups_x_, gy, 1);
    };

    auto cull = graph.add_pass("instance_cull", rhi::PassType::compute);
    if (in.cascades.valid()) cull.reads(in.cascades, rhi::ResourceUsage::buffer_read_compute);
    if (gpu_.valid()) cull.reads(gpu_.handle, rhi::ResourceUsage::buffer_read_compute);
    if (h_history_.valid()) cull.writes(h_history_, rhi::ResourceUsage::buffer_write_compute);
    cull.writes(counts, rhi::ResourceUsage::buffer_write_compute)
        .writes(h_chunk_counts_, rhi::ResourceUsage::buffer_write_compute)
        .writes(h_decisions_, rhi::ResourceUsage::buffer_write_compute)
        .execute([this, dispatch_chunks](rhi::PassContext& ctx) {
            dispatch_chunks(ctx, kernels_->cull);
        });

    // The first slot of each chunk's survivors in each bucket: an exclusive
    // scan over the draw's chunks, so a bucket lists its instances in index
    // order whatever order the workgroups ran in (#599).
    (void)graph.add_pass("instance_cull_scan", rhi::PassType::compute)
        .writes(h_chunk_counts_, rhi::ResourceUsage::buffer_write_compute) // read-modify-write
        .execute([this](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            const Kernel& k = kernels_->scan;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, k.pipeline.handle());
            k.set.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, k.pipeline.layout(), 0);
            vkCmdDispatch(cmd,
                          detail::groups_of(view_count_ * draw_count_total_ * lod_bucket_count, 64),
                          1, 1);
        });

    (void)graph.add_pass("instance_cull_finalize", rhi::PassType::compute)
        .reads(counts, rhi::ResourceUsage::buffer_read_compute)
        .writes(h_offsets_, rhi::ResourceUsage::buffer_write_compute)
        .writes(h_commands_, rhi::ResourceUsage::buffer_write_compute)
        .writes(h_draw_counts_, rhi::ResourceUsage::buffer_write_compute)
        .execute([this](rhi::PassContext& ctx) {
            const VkCommandBuffer cmd = ctx.cmd();
            const Kernel& k = kernels_->finalize;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, k.pipeline.handle());
            k.set.bind(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, k.pipeline.layout(), 0);
            vkCmdDispatch(cmd, detail::groups_of(view_count_ * draw_count_total_, 64), 1, 1);
        });

    (void)graph.add_pass("instance_cull_scatter", rhi::PassType::compute)
        .reads(h_offsets_, rhi::ResourceUsage::buffer_read_compute)
        .reads(h_decisions_, rhi::ResourceUsage::buffer_read_compute)
        .reads(h_chunk_counts_, rhi::ResourceUsage::buffer_read_compute)
        .writes(h_visible_, rhi::ResourceUsage::buffer_write_compute)
        .execute([this, dispatch_chunks](rhi::PassContext& ctx) {
            dispatch_chunks(ctx, kernels_->scatter);
        });
    return {};
}

void InstanceCuller::declare_reads(rhi::RenderGraph::PassBuilder& pass) const {
    if (!h_visible_.valid()) return;
    // The GPU-sourced draws' vertex shaders read their records there.
    if (gpu_.valid()) pass.reads(gpu_.handle, rhi::ResourceUsage::buffer_read_vertex);
    pass.reads(h_visible_, rhi::ResourceUsage::buffer_read_vertex)
        .reads(h_commands_, rhi::ResourceUsage::buffer_read_indirect)
        .reads(h_draw_counts_, rhi::ResourceUsage::buffer_read_indirect);
}

VkDeviceAddress InstanceCuller::visible_address(std::uint32_t view) const {
    if (visible_address_ == 0) return 0;
    return visible_address_ +
           VkDeviceSize{view} * 2 * instance_count_ * sizeof(VisibleInstanceGpu);
}

bool InstanceCuller::may_fade(std::uint32_t draw) const {
    return indirect_ && draw < records_.size() && records_[draw].fades;
}

void InstanceCuller::draw(VkCommandBuffer cmd, std::uint32_t view, std::uint32_t draw,
                          CullHalf half) const {
    if (draw >= records_.size() || view >= view_count_) return;
    const DrawRecord& r = records_[draw];
    if (r.command_count == 0) return;
    const std::uint32_t per_half = r.command_count / kHalves;
    if (!indirect_) {
        // Direct fallback: the visible list holds the draw's whole range at
        // LOD 0, solid (its first per_half / lod_count ranges).
        if (half != CullHalf::solid) return;
        const auto* sub = static_cast<const std::uint32_t*>(submeshes_.mapped()) +
                          std::size_t{r.first_command / 2} * 2;
        const std::uint32_t submesh_count = per_half / std::max(r.lod_count, 1U);
        for (std::uint32_t k = 0; k < submesh_count; ++k) {
            vkCmdDrawIndexed(cmd, sub[2 * k], r.instance_count, sub[2 * k + 1], 0,
                             2 * r.first_instance);
        }
        return;
    }
    const std::uint32_t h = half == CullHalf::fading ? 1U : 0U;
    const VkDeviceSize first =
        (VkDeviceSize{view} * command_count_ + r.first_command + h * per_half) * kCommandStride;
    if (draw_count_) {
        const VkDeviceSize count_offset =
            ((VkDeviceSize{view} * draw_count_total_ + draw) * kHalves + h) *
            sizeof(std::uint32_t);
        vkCmdDrawIndexedIndirectCount(cmd, commands_.handle(), first, draw_counts_.handle(),
                                      count_offset, per_half, kCommandStride);
    } else if (multi_draw_) {
        vkCmdDrawIndexedIndirect(cmd, commands_.handle(), first, per_half, kCommandStride);
    } else {
        for (std::uint32_t k = 0; k < per_half; ++k) {
            vkCmdDrawIndexedIndirect(cmd, commands_.handle(), first + VkDeviceSize{k} * kCommandStride,
                                     1, kCommandStride);
        }
    }
}

} // namespace engine::renderer
