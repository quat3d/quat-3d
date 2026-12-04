#pragma once

// The surface lookup of lib/gi_lookup.slang (gi_surface, what the lighting
// pass and the forward passes read) run at a list of points on the GPU
// through gi_surface_probe.slang, against a cache's atlases as they are after
// its last update (#572): the cache's indirect light along a line of points,
// and what each of the eight probes around a point contributed.

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/renderer/probe_volume.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/rhi/render_graph.hpp"
#include "renderer/compute_kernel.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace quat::test::gi {

// One probe of the finest level's cell around a looked-up point, as
// gi_surface_probe.slang reports it.
struct SurfaceProbe {
    float weight = 0.0F;     // before the trilinear factor: wrap x Chebyshev, crushed
    float trilinear = 0.0F;
    float wrap = 0.0F;
    float visibility = 0.0F; // max(0.05, Chebyshev)
    float light = 0.0F;      // the probe's irradiance (luminance) along the normal
    bool  active = false;
    float distance = 0.0F;   // biased point to probe
    float mean_hit = 0.0F;   // the probe's mean hit distance toward the point
};

struct SurfaceLookup {
    glm::vec3                  irradiance{0.0F}; // E / pi over a zero fallback
    float                      coverage = 0.0F;
    std::array<SurfaceProbe, 8> probes{};
};

struct SurfacePush {
    std::uint32_t count = 0;
    std::uint32_t pad[3] = {};
    glm::vec4     view{0.0F, 0.0F, -1.0F, 0.0F};
    glm::vec4     open{0.0F}; // x 1: switched-off probes light by their ambient
};

// gi_surface (`open` false) or gi_surface_open (true: the lookup the
// transparent pass makes) at `points` with `normals`, seen along `view`.
inline std::expected<std::vector<SurfaceLookup>, engine::core::Error>
gpu_surface(quat::test::GpuContext& g, const engine::renderer::ProbeVolume& probes,
            const engine::renderer::GpuProbeVolume& c, std::span<const glm::vec3> points,
            std::span<const glm::vec3> normals, const glm::vec3& view, bool open = false) {
    namespace rhi = engine::rhi;
    namespace rd = engine::renderer::detail;
    namespace r = engine::renderer;
    using engine::core::Error;
    const VkDevice vk = g.device.handle();
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(vk);
    const std::array<rhi::BindingRequest, 9> bindings{{
        {"g_volume", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
        {"g_irradiance", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_ambient", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_visibility", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_probe_data", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_linear", VK_DESCRIPTOR_TYPE_SAMPLER},
        {"g_in", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_debug", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    }};
    auto kernel = rd::build_compute_kernel(g.device, fns, g.cache, g.shader_dir, "gi_surface_probe",
                                           bindings, sizeof(SurfacePush), "gi surface probe");
    if (!kernel) return std::unexpected(kernel.error());
    auto set = rd::make_descriptor(g.device, g.allocator, fns, *kernel);
    if (!set) return std::unexpected(set.error());
    const auto host_buffer = [&](VkDeviceSize bytes, VkBufferUsageFlags usage) {
        return g.allocator.create_buffer(
            bytes, usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    };
    auto constants = host_buffer(sizeof(c), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (!constants) return std::unexpected(constants.error());
    std::memcpy(constants->mapped(), &c, sizeof(c));
    if (auto f = constants->flush(); !f) return std::unexpected(f.error());
    const std::size_t n = points.size();
    std::vector<glm::vec4> in;
    for (std::size_t i = 0; i < n; ++i) {
        in.emplace_back(points[i], 0.0F);
        in.emplace_back(normals[i], 0.0F);
    }
    const VkDeviceSize out_bytes = n * sizeof(glm::vec4);
    auto in_buf = host_buffer(2 * out_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!in_buf) return std::unexpected(in_buf.error());
    auto out_buf = host_buffer(out_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!out_buf) return std::unexpected(out_buf.error());
    auto debug_buf = host_buffer(16 * out_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!debug_buf) return std::unexpected(debug_buf.error());
    std::memcpy(in_buf->mapped(), in.data(), 2 * out_bytes);
    if (auto f = in_buf->flush(); !f) return std::unexpected(f.error());

    const auto view_of = [&](const rhi::GpuImage* img, VkFormat format) {
        return rhi::create_image_view(vk, img->handle(), format);
    };
    auto irradiance = view_of(probes.irradiance_atlas(), r::gi_irradiance_format);
    if (!irradiance) return std::unexpected(irradiance.error());
    auto ambient = view_of(probes.ambient_atlas(), r::gi_ambient_format);
    if (!ambient) return std::unexpected(ambient.error());
    auto visibility = view_of(probes.visibility_atlas(), r::gi_visibility_format);
    if (!visibility) return std::unexpected(visibility.error());
    auto data = view_of(probes.probe_data_atlas(), r::gi_probe_data_format);
    if (!data) return std::unexpected(data.error());
    auto sampler = rhi::create_sampler(vk, rhi::SamplerAddress::clamp_to_edge);
    if (!sampler) return std::unexpected(sampler.error());

    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const auto& k = kernel->slots;
    set->write_uniform_buffer(k[0], rhi::buffer_device_address(vk, *constants), sizeof(c));
    set->write_sampled_image(k[1], irradiance->handle(), ro);
    set->write_sampled_image(k[2], ambient->handle(), ro);
    set->write_sampled_image(k[3], visibility->handle(), ro);
    set->write_sampled_image(k[4], data->handle(), ro);
    set->write_sampler(k[5], sampler->handle());
    set->write_storage_buffer(k[6], rhi::buffer_device_address(vk, *in_buf), 2 * out_bytes);
    set->write_storage_buffer(k[7], rhi::buffer_device_address(vk, *out_buf), out_bytes);
    set->write_storage_buffer(k[8], rhi::buffer_device_address(vk, *debug_buf), 16 * out_bytes);
    SurfacePush push;
    push.count = static_cast<std::uint32_t>(n);
    push.view = glm::vec4(view, 0.0F);
    push.open = glm::vec4(open ? 1.0F : 0.0F, 0.0F, 0.0F, 0.0F);
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        kernel->dispatch(cmd, *set, &push, rd::groups_of(push.count, 64), 1, 1);
        VkMemoryBarrier2 to_host{};
        to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        to_host.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        to_host.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &to_host;
        vkCmdPipelineBarrier2(cmd, &dep);
    });
    if (!done) return std::unexpected(done.error());
    if (auto inv = out_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    if (auto inv = debug_buf->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    std::vector<glm::vec4> out(n);
    std::memcpy(out.data(), out_buf->mapped(), out_bytes);
    std::vector<glm::vec4> debug(16 * n);
    std::memcpy(debug.data(), debug_buf->mapped(), 16 * out_bytes);
    std::vector<SurfaceLookup> result(n);
    for (std::size_t i = 0; i < n; ++i) {
        result[i].irradiance = glm::vec3(out[i]);
        result[i].coverage = out[i].w;
        for (std::size_t p = 0; p < 8; ++p) {
            const glm::vec4 a = debug[i * 16 + p * 2];
            const glm::vec4 b = debug[i * 16 + p * 2 + 1];
            result[i].probes[p] = {a.x, a.y, a.z, a.w, b.x, b.y > 0.5F, b.z, b.w};
        }
    }
    return result;
}

} // namespace quat::test::gi
