// TerrainSynthPass's terrain edit hook-up (G19.1): a job whose tile some
// stamps reach runs TerrainEditPass on its finished heights, uploads the
// paint into an RGBA8 image next to the tile image, and reads back the
// generated heights and the paint with the edited heights.

#include <cstring>

#include "terrain_synth_job.hpp"

namespace engine::renderer {

std::expected<void, core::Error> TerrainSynthPass::State::start_edits(Job& job,
                                                                      VkDeviceSize scalar) const {
    if (job.edit_request.packed.stamps.empty() || !edit.valid()) return {};
    auto target = edit.prepare(std::move(job.edit_request.packed), job.params.world_tile, job.res,
                               job.params.tile_size_m,
                               rhi::buffer_device_address(job.device, job.out), scalar);
    if (!target) return std::unexpected(target.error());
    job.edit = std::move(*target);
    auto paint = allocator->create_image(VK_FORMAT_R8G8B8A8_UNORM, {job.res, job.res},
                                         VK_IMAGE_USAGE_SAMPLED_BIT |
                                             VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                             VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    if (!paint) return std::unexpected(paint.error());
    job.paint = std::move(*paint);
    return {};
}

TerrainSynthPass::State::EditHandles
TerrainSynthPass::State::add_edit_passes(rhi::RenderGraph& graph, Job* job,
                                         rhi::ResourceHandle out, VkDeviceSize scalar,
                                         VkExtent2D extent) const {
    EditHandles h;
    if (!job->edit) return h;
    const TerrainEditPass::Target& t = *job->edit;
    h.base = graph.import_buffer("terrain_edit_base", t.base.handle(), scalar);
    h.paint = graph.import_buffer("terrain_edit_paint", t.paint.handle(), scalar);
    const rhi::ResourceHandle scratch =
        graph.import_buffer("terrain_edit_scratch", t.scratch.handle(), scalar);
    // buffer_write_compute carries read + write access: ordered after the
    // last erosion slice that wrote `out`.
    (void)graph.add_pass("terrain_edit", rhi::PassType::compute)
        .writes(out, rhi::ResourceUsage::buffer_write_compute)
        .writes(h.base, rhi::ResourceUsage::buffer_write_compute)
        .writes(h.paint, rhi::ResourceUsage::buffer_write_compute)
        .writes(scratch, rhi::ResourceUsage::buffer_write_compute)
        .execute([state = this, job](rhi::PassContext& ctx) {
            state->edit.record(ctx.cmd(), *job->edit);
        });

    h.paint_image = graph.import_image("terrain_edit_paint_image", job->paint.handle(),
                                       VK_NULL_HANDLE, VK_FORMAT_R8G8B8A8_UNORM, extent,
                                       VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {extent.width, extent.height, 1};
    (void)graph.add_pass("terrain_edit_upload", rhi::PassType::transfer)
        .reads(h.paint, rhi::ResourceUsage::transfer_src)
        .writes(h.paint_image, rhi::ResourceUsage::transfer_dst)
        .execute([paint = h.paint, image = h.paint_image, region](rhi::PassContext& ctx) {
            vkCmdCopyBufferToImage(ctx.cmd(), ctx.resolve(paint).buffer, ctx.resolve(image).image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        });
    return h;
}

void TerrainSynthPass::State::copy_edit_readback(rhi::PassContext& ctx, const Job& /*job*/,
                                                 const EditHandles& h, rhi::ResourceHandle readback,
                                                 VkDeviceSize scalar) {
    const VkCommandBuffer cmd = ctx.cmd();
    const VkBuffer dst = ctx.resolve(readback).buffer;
    const VkBufferCopy base{0, scalar, scalar};
    vkCmdCopyBuffer(cmd, ctx.resolve(h.base).buffer, dst, 1, &base);
    const VkBufferCopy paint{0, 2 * scalar, scalar};
    vkCmdCopyBuffer(cmd, ctx.resolve(h.paint).buffer, dst, 1, &paint);
}

void TerrainSynthPass::State::unpack_edits(Job& job, terrain::Heightmap& map,
                                           rhi::GpuImage& paint) {
    const auto* bytes = static_cast<const std::byte*>(job.readback.mapped());
    const std::size_t n = job.texels();
    map.base_heights.resize(n);
    std::memcpy(map.base_heights.data(), bytes + n * sizeof(float), n * sizeof(float));
    map.paint.resize(n);
    std::memcpy(map.paint.data(), bytes + 2 * n * sizeof(float), n * sizeof(std::uint32_t));
    terrain::fingerprint_edit_cells(map);
    paint = std::move(job.paint);
}

} // namespace engine::renderer
