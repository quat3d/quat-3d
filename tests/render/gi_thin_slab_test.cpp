// #504: the GI voxel tracer does not let rays through slabs thinner than a
// voxel. The question came from gi-room, where a probe above the 0.4 m roof
// (0.5 to 0.67 m voxels) reads a visibility distance longer than the roof's;
// run through the real shaders, no ray passes: this test pins that down so a
// change to the voxeliser or the march cannot start letting light under thin
// roofs. The march (lib/gi_voxels.slang's voxel_march, through
// gi_march_probe.slang) is run from both sides of slabs 0.05 to 0.4 m thick —
// less than a voxel — along all three axes and tilted, at several offsets
// against the voxel lattice, and every ray must hit. A hit may land a few
// centimetres behind the slab's face (the voxel's mean plane is stored to
// 1/255 of a voxel) or inside the slab at a grazing angle, never beyond the
// slab: t <= (distance to the face) + thickness / cos(incidence) + slack.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/renderer/probe_grid.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/descriptor_buffer.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/gi_fixtures.hpp"
#include "renderer/compute_kernel.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace {

using namespace quat::test::gi;
namespace rd = engine::renderer::detail;

struct MarchPush {
    std::uint32_t count = 0;
    std::uint32_t pad[3] = {};
};

// One slab: a box 8 x `thickness` x 8 m (object space, thin along y)
// rotated by `axis_rotation`, then by `tilt` about z, centred `offset` m
// along its normal from `centre`.
struct Slab {
    glm::mat4 model{1.0F};
    glm::vec3 normal{0.0F, 1.0F, 0.0F};
    glm::vec3 centre{0.0F};
    float     thickness = 0.0F;
};

Slab make_slab(int axis, float tilt_deg, float thickness, float offset, const glm::vec3& at) {
    glm::mat4 rot(1.0F);
    if (axis == 0) rot = glm::rotate(glm::mat4(1.0F), glm::radians(90.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    if (axis == 2) rot = glm::rotate(glm::mat4(1.0F), glm::radians(90.0F), glm::vec3(1.0F, 0.0F, 0.0F));
    rot = glm::rotate(glm::mat4(1.0F), glm::radians(tilt_deg), glm::vec3(0.0F, 0.0F, 1.0F)) * rot;
    Slab s;
    s.thickness = thickness;
    s.normal = glm::normalize(glm::vec3(rot * glm::vec4(0.0F, 1.0F, 0.0F, 0.0F)));
    s.centre = at + s.normal * offset;
    s.model = glm::translate(glm::mat4(1.0F), s.centre) * rot;
    return s;
}

struct MarchResult {
    std::vector<glm::vec4> out;
};

// Marches `rays` (pairs: origin + t_max, direction) through `tracer`'s
// voxel scene (level 0) on the GPU.
std::expected<MarchResult, Error> march(quat::test::GpuContext& g, const r::VoxelTracer& tracer,
                                        std::span<const glm::vec4> rays) {
    const VkDevice vk = g.device.handle();
    const rhi::DescriptorBufferFunctions fns = rhi::DescriptorBufferFunctions::load(vk);
    const std::array<rhi::BindingRequest, 6> bindings{{
        {"g_voxels", VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER},
        {"g_vox_albedo", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_vox_normals", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_vox_positions", VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE},
        {"g_rays", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {"g_out", VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    }};
    auto kernel = rd::build_compute_kernel(g.device, fns, g.cache, g.shader_dir, "gi_march_probe",
                                           bindings, sizeof(MarchPush), "gi march probe");
    if (!kernel) return std::unexpected(kernel.error());
    auto set = rd::make_descriptor(g.device, g.allocator, fns, *kernel);
    if (!set) return std::unexpected(set.error());
    const auto host_buffer = [&](VkDeviceSize bytes, VkBufferUsageFlags usage) {
        return g.allocator.create_buffer(
            bytes, usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    };
    // The cascade constants the tracer itself builds for one level.
    r::GpuVoxelCascade vc;
    vc.info = {1, 0, 0, 0};
    vc.levels[0] = r::make_gpu_voxel_scene(tracer.volume(0), glm::vec3(0.0F), {}, 0);
    auto constants = host_buffer(sizeof(vc), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    if (!constants) return std::unexpected(constants.error());
    std::memcpy(constants->mapped(), &vc, sizeof(vc));
    if (auto f = constants->flush(); !f) return std::unexpected(f.error());
    const VkDeviceSize in_bytes = rays.size() * sizeof(glm::vec4);
    const VkDeviceSize out_bytes = rays.size() / 2 * sizeof(glm::vec4);
    auto in_buf = host_buffer(in_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!in_buf) return std::unexpected(in_buf.error());
    auto out_buf = host_buffer(out_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (!out_buf) return std::unexpected(out_buf.error());
    std::memcpy(in_buf->mapped(), rays.data(), in_bytes);
    if (auto f = in_buf->flush(); !f) return std::unexpected(f.error());

    const auto view_of = [&](const rhi::GpuImage* img, VkFormat format) {
        return rhi::create_image_view(vk, img->handle(), format, VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                      VK_IMAGE_VIEW_TYPE_3D);
    };
    auto albedo = view_of(tracer.albedo_volume(), r::gi_voxel_albedo_format);
    if (!albedo) return std::unexpected(albedo.error());
    auto normals = view_of(tracer.normal_volume(), r::gi_voxel_normal_format);
    if (!normals) return std::unexpected(normals.error());
    auto positions = view_of(tracer.position_volume(), r::gi_voxel_position_format);
    if (!positions) return std::unexpected(positions.error());
    constexpr VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const auto& k = kernel->slots;
    set->write_uniform_buffer(k[0], rhi::buffer_device_address(vk, *constants), sizeof(vc));
    set->write_sampled_image(k[1], albedo->handle(), ro);
    set->write_sampled_image(k[2], normals->handle(), ro);
    set->write_sampled_image(k[3], positions->handle(), ro);
    set->write_storage_buffer(k[4], rhi::buffer_device_address(vk, *in_buf), in_bytes);
    set->write_storage_buffer(k[5], rhi::buffer_device_address(vk, *out_buf), out_bytes);
    MarchPush push;
    push.count = static_cast<std::uint32_t>(rays.size() / 2);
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
    MarchResult out;
    out.out.resize(rays.size() / 2);
    std::memcpy(out.out.data(), out_buf->mapped(), out_bytes);
    return out;
}

// Voxelises `slab` (cascade around `camera`, one level) and marches rays at
// it from both sides; returns the rays that passed it or hit past it, as
// text, and how many rays were cast.
std::expected<std::pair<int, std::string>, Error>
rays_past_slab(quat::test::GpuContext& g, const Slab& slab, std::mt19937& rng) {
    auto material = upload_color(g, glm::vec3(0.7F));
    if (!material) return std::unexpected(material.error());
    auto mesh = occ::upload_box(g, {-4.0F, -0.5F * slab.thickness, -4.0F},
                                {4.0F, 0.5F * slab.thickness, 4.0F});
    if (!mesh) return std::unexpected(mesh.error());
    const std::vector<r::DrawItem> items{{&*mesh, &*material, slab.model}};
    const r::InstancedDrawList draws = r::batch_draws(items);
    r::GiSettings s = test_gi();
    s.cascades = 1;
    const r::ProbeCascade cascade = r::probe_cascade_around(s, slab.centre, nullptr);
    auto tracer = r::VoxelTracer::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!tracer) return std::unexpected(tracer.error());
    {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        r::VoxelSceneInputs in;
        in.draws = &draws;
        if (auto ok = (*tracer)->prepare(graph, 0, cascade, in); !ok) return std::unexpected(ok.error());
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { graph.execute(cmd); });
        if (!done) return std::unexpected(done.error());
    }
    // Rays from 1.5 m off the slab's mid-plane, on either side, within 2 m of
    // the slab's centre across it, toward it.
    std::uniform_real_distribution<float> unit(-1.0F, 1.0F);
    std::normal_distribution<float> gauss;
    std::vector<glm::vec4> rays;
    struct Expect {
        float face = 0.0F;  // distance to the slab's near face
        float inside = 0.0F; // thickness / cos(incidence)
        glm::vec3 from{0.0F};
    };
    std::vector<Expect> expect;
    while (expect.size() < 192) {
        const float side = unit(rng) < 0.0F ? -1.0F : 1.0F;
        glm::vec3 dir(gauss(rng), gauss(rng), gauss(rng));
        dir = glm::normalize(dir);
        const float cosine = glm::dot(dir, slab.normal) * -side; // toward the slab
        if (cosine < 0.15F) continue;
        glm::vec3 across(unit(rng), unit(rng), unit(rng));
        across -= slab.normal * glm::dot(across, slab.normal);
        const glm::vec3 from = slab.centre + 2.0F * across + slab.normal * side * 1.5F;
        const float face = (1.5F - 0.5F * slab.thickness) / cosine;
        // The face point must be well inside the slab's 8 x 8 m extent.
        const glm::vec3 p = from + dir * face - slab.centre;
        if (glm::length(p - slab.normal * glm::dot(p, slab.normal)) > 3.0F) continue;
        rays.emplace_back(from, 60.0F);
        rays.emplace_back(dir, 0.0F);
        expect.push_back({face, slab.thickness / cosine, from});
    }
    auto got = march(g, **tracer, rays);
    if (!got) return std::unexpected(got.error());
    const float voxel = (*tracer)->volume(0).voxel_size;
    int bad = 0;
    std::string text;
    for (std::size_t i = 0; i < expect.size(); ++i) {
        const glm::vec4 h = got->out[i];
        // Slack: the hit lands on the voxel's mean plane, up to a voxel from
        // the face for the voxels that hold part of a tilted face.
        const float latest = expect[i].face + expect[i].inside + 0.25F * voxel;
        if (h.y < 0.5F || h.x > latest) {
            if (++bad <= 3) {
                text += std::format("ray {} from ({:.2f} {:.2f} {:.2f}): hit {} at {:.3f} m, slab "
                                    "face at {:.3f} m, at the latest {:.3f} m; ",
                                    i, expect[i].from.x, expect[i].from.y, expect[i].from.z,
                                    h.y > 0.5F ? 1 : 0, h.x, expect[i].face, latest);
            }
        }
    }
    return std::pair{bad, text};
}

TEST(GpuGiThinSlab, NoRayPassesASlabThinnerThanAVoxel) {
    QUAT_REQUIRE_GPU(g);
    std::mt19937 rng(504);
    const glm::vec3 at{0.0F, 2.0F, 0.0F};
    int slabs = 0;
    int rays_total = 0;
    // Axis-aligned along each axis, and tilted 25 and 60 degrees about z;
    // thicknesses below the 0.5 m voxel; offsets that put the faces at
    // several places in a voxel (0, 0.1, 0.25 and 0.4 m off the lattice).
    for (const float tilt : {0.0F, 25.0F, 60.0F}) {
        for (const int axis : {0, 1, 2}) {
            if (tilt != 0.0F && axis != 1) continue;
            for (const float thickness : {0.05F, 0.1F, 0.2F, 0.4F}) {
                for (const float offset : {0.0F, 0.1F, 0.25F, 0.4F}) {
                    const Slab slab = make_slab(axis, tilt, thickness, offset, at);
                    auto result = rays_past_slab(*g, slab, rng);
                    ASSERT_OK(result);
                    EXPECT_EQ(result->first, 0)
                        << "rays past the slab: tilt " << tilt << " axis " << axis << " thickness "
                        << thickness << " offset " << offset << ": " << result->second;
                    ++slabs;
                    rays_total += 192;
                }
            }
        }
    }
    RecordProperty("summary", std::to_string(slabs) + " slabs, " + std::to_string(rays_total) +
                                  " rays, none past a slab");
}

} // namespace
