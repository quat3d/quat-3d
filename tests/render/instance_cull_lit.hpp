#pragma once

// The lit scene of the GPU instance cull tests (instance_cull_gpu_test.cpp,
// instance_cull_gpu_source_test.cpp): the boxes field on a floor, drawn by
// the GBuffer and shadow passes and lit.

#include <cstring>
#include <expected>
#include <functional>
#include <utility>

#include <glm/glm.hpp>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/csm.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/hiz_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/shadow_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/instance_cull_fixtures.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace quat::test::cull {

// The scattered field on a floor, with the passes that light it.
struct Lit {
    asset::MeshAsset     floor;
    asset::MeshAsset     a;
    asset::MeshAsset     b;
    asset::MaterialAsset grey;
    r::MeshPass          mesh;
    r::HiZPass           hiz;
    r::ShadowPass        shadow;
    r::LightingPass      lighting;
};

inline std::expected<void, Error> make_lit(quat::test::GpuContext& g, Lit& out) {
    auto floor = occ::upload_box(g, {-150.0F, -0.5F, -200.0F}, {150.0F, 0.0F, 30.0F});
    if (!floor) return std::unexpected(floor.error());
    auto a = unit_box(g, false);
    if (!a) return std::unexpected(a.error());
    auto b = unit_box(g, true);
    if (!b) return std::unexpected(b.error());
    auto grey = occ::upload_grey(g);
    if (!grey) return std::unexpected(grey.error());
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    auto hiz = r::HiZPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!hiz) return std::unexpected(hiz.error());
    auto shadow = r::ShadowPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!shadow) return std::unexpected(shadow.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());
    out.floor = std::move(*floor);
    out.a = std::move(*a);
    out.b = std::move(*b);
    out.grey = std::move(*grey);
    out.mesh = std::move(*mesh);
    out.hiz = std::move(*hiz);
    out.shadow = std::move(*shadow);
    out.lighting = std::move(*lighting);
    return {};
}

// GBuffer -> (Hi-Z, when the cascades fit to its depth bounds) -> cascades
// -> lighting of the field (plus the floor, which casts too); returns the
// HDR image, and the frame's cascades in `cascades` when given. `edit`, when
// set, changes the list once the graph exists (e.g. to draw some of it from
// a GPU-written array, which it imports).
inline std::expected<quat::test::HostImage, Error>
render_lit(quat::test::GpuContext& g, Lit& lit, const r::CsmSettings& csm, r::GpuCascades* cascades = nullptr,
           const std::function<void(r::InstancedDrawList&, rhi::RenderGraph&)>& edit = {}) {
    constexpr VkExtent2D extent{320, 240};
    const occ::Camera cam = occ::look_at(k_eye, k_target, 60.0F, 4.0F / 3.0F, 0.1F, 150.0F);
    r::InstancedDrawList list = scatter(lit.a, lit.b, &lit.grey);
    r::InstancedDraw floor_draw;
    floor_draw.mesh = &lit.floor;
    floor_draw.material = &lit.grey;
    floor_draw.first_instance = static_cast<std::uint32_t>(list.instances.size());
    floor_draw.instance_count = 1;
    list.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    list.draws.push_back(floor_draw);

    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    if (edit) edit(list, graph);
    auto gbuffer = lit.mesh.add_to_graph(graph, extent, cam.view_proj, list);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    std::expected<r::HiZTargets, Error> hiz = r::HiZTargets{};
    if (csm.gpu_depth_bounds) hiz = lit.hiz.add_to_graph(graph, gbuffer->depth, extent);
    if (!hiz) return std::unexpected(hiz.error());
    auto shadows = lit.shadow.add_to_graph(graph, csm_view(cam), csm,
                                           csm.gpu_depth_bounds ? &*hiz : nullptr, list);
    if (!shadows) return std::unexpected(shadows.error());
    std::expected<rhi::GpuBuffer, Error> fitted = rhi::GpuBuffer{};
    if (cascades != nullptr) {
        fitted = read_back(g, graph, shadows->cascades, sizeof(r::GpuCascades), "read_cascades");
        if (!fitted) return std::unexpected(fitted.error());
    }
    r::DirectionalLightParams sun;
    sun.direction = glm::vec4(k_to_light, 0.0F);
    sun.color = {1.0F, 1.0F, 1.0F, 3.0F};
    sun.ambient = {0.05F, 0.05F, 0.05F, 0.0F};
    r::LightingOcclusion occlusion;
    occlusion.shadows = *shadows;
    occlusion.csm = csm;
    occlusion.projection = cam.proj;
    auto hdr = lit.lighting.add_to_graph(graph, *gbuffer, extent, sun,
                                         glm::inverse(cam.view_proj), cam.position, occlusion);
    if (!hdr) return std::unexpected(hdr.error());
    auto image = quat::test::render_to_host(g, graph, *hdr, extent, 8);
    if (image && cascades != nullptr) {
        (void)fitted->invalidate_mapped();
        std::memcpy(cascades, fitted->mapped(), sizeof(*cascades));
    }
    return image;
}

} // namespace quat::test::cull
