#pragma once

// Shared by the GPU instance cull tests (instance_cull_gpu_test.cpp, R9.4.1;
// instance_lod_gpu_test.cpp, R9.4.2): a field of boxes, CPU-fitted cascades
// and buffer read-back through a render graph.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/core/error.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace quat::test::cull {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
using engine::core::Error;

inline const glm::vec3 k_eye(0.0F, 4.0F, 6.0F);
inline const glm::vec3 k_target(0.0F, 0.0F, -30.0F);
inline const glm::vec3 k_to_light = glm::normalize(glm::vec3(-0.5F, 1.0F, 0.3F));

// A unit box with bounds and, when `split`, two submeshes (two draws'
// worth of indirect commands).
inline std::expected<asset::MeshAsset, Error> unit_box(quat::test::GpuContext& g, bool split) {
    auto box = occ::upload_box(g, glm::vec3(-0.5F), glm::vec3(0.5F));
    if (!box) return std::unexpected(box.error());
    box->bounds = {glm::vec3(-0.5F), glm::vec3(0.5F)};
    if (split) {
        const std::uint32_t half = box->index_count / 2;
        box->submeshes = {asset::SubMesh{0, half, 0},
                          asset::SubMesh{half, box->index_count - half, 0}};
    }
    return box;
}

// A field of boxes around the camera and far beyond it, in two draws (the
// second split into two submeshes), with scales from pebbles to towers.
inline r::InstancedDrawList scatter(const asset::MeshAsset& a, const asset::MeshAsset& b,
                             const asset::MaterialAsset* material) {
    r::InstancedDrawList list;
    std::uint32_t        seed = 12345U;
    const auto rnd = [&seed]() {
        seed = seed * 1664525U + 1013904223U;
        return static_cast<float>(seed >> 8) / 16777216.0F;
    };
    for (int d = 0; d < 2; ++d) {
        r::InstancedDraw draw;
        draw.mesh = d == 0 ? &a : &b;
        draw.material = material;
        draw.first_instance = static_cast<std::uint32_t>(list.instances.size());
        for (int i = 0; i < 300; ++i) {
            const glm::vec3 p(rnd() * 240.0F - 120.0F, rnd() * 3.0F, rnd() * 240.0F - 180.0F);
            const float s = 0.05F + rnd() * rnd() * 4.0F;
            glm::mat4 m = glm::translate(glm::mat4(1.0F), p);
            m = glm::rotate(m, rnd() * 6.2831853F, glm::vec3(0.0F, 1.0F, 0.0F));
            m = glm::scale(m, glm::vec3(s, s * (0.5F + rnd() * 2.0F), s));
            list.instances.push_back(r::make_instance_data(m));
        }
        draw.instance_count = static_cast<std::uint32_t>(list.instances.size()) - draw.first_instance;
        list.draws.push_back(draw);
    }
    return list;
}

inline r::CsmView csm_view(const occ::Camera& cam) { return {cam.view, cam.proj, k_to_light}; }

inline r::CsmSettings cpu_fit_settings() {
    r::CsmSettings s;
    s.gpu_depth_bounds = false; // CPU-fitted cascades: the test knows them
    s.max_distance = 100.0F;
    s.caster_distance = 60.0F;
    return s;
}

// Copies `src` (a graph buffer) into a host buffer at the end of `graph`.
inline std::expected<rhi::GpuBuffer, Error> read_back(quat::test::GpuContext& g, rhi::RenderGraph& graph,
                                               rhi::ResourceHandle src, VkDeviceSize bytes,
                                               const char* name) {
    auto host = quat::test::host_readback_buffer(g.allocator, std::max<VkDeviceSize>(bytes, 4));
    if (!host) return std::unexpected(host.error());
    const VkBuffer dst = host->handle();
    (void)graph.add_pass(name, rhi::PassType::transfer)
        .reads(src, rhi::ResourceUsage::transfer_src)
        .execute([=](rhi::PassContext& ctx) {
            const VkBufferCopy region{0, 0, bytes};
            if (bytes > 0) vkCmdCopyBuffer(ctx.cmd(), ctx.resolve(src).buffer, dst, 1, &region);
        });
    return host;
}

inline std::expected<void, Error> run(quat::test::GpuContext& g, rhi::RenderGraph& graph) {
    if (auto c = graph.compile(); !c) return std::unexpected(c.error());
    return quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        quat::test::transfer_to_host_barrier(cmd);
    });
}

inline std::vector<std::uint32_t> host_u32(const rhi::GpuBuffer& b, std::size_t count) {
    std::vector<std::uint32_t> out(count);
    (void)b.invalidate_mapped();
    std::memcpy(out.data(), b.mapped(), count * sizeof(std::uint32_t));
    return out;
}

} // namespace quat::test::cull
