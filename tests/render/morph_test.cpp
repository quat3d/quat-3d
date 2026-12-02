// The morph-target compute pass (#302): vertices morph by the weighted sum of
// their sparse target deltas (glTF 2.0 3.7.2.2), checked against a CPU
// reference; last frame's weights morph the previous positions (velocity);
// and the morphed buffer feeds the skinning pass, previous positions
// included.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/mesh_types.hpp"
#include "engine/renderer/morph_pass.hpp"
#include "engine/renderer/skinning_pass.hpp"
#include "support/expect_ok.hpp"
#include "support/glm_near.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
using engine::core::Error;

constexpr std::size_t k_vertices = 5;
constexpr std::size_t k_targets = 3;

// Dense deltas [target][vertex]: position, normal, tangent.
struct Dense {
    std::array<std::array<glm::vec3, k_vertices>, k_targets> pos{};
    std::array<std::array<glm::vec3, k_vertices>, k_targets> nrm{};
    std::array<std::array<glm::vec3, k_vertices>, k_targets> tan{};
};

std::array<asset::Vertex, k_vertices> base() {
    std::array<asset::Vertex, k_vertices> v{};
    for (std::size_t i = 0; i < k_vertices; ++i) {
        v[i].position = {static_cast<float>(i), 0.5F * static_cast<float>(i), -1.0F};
        v[i].normal = {0.0F, 0.0F, 1.0F};
        v[i].uv = {0.1F * static_cast<float>(i), 0.9F};
        v[i].tangent = {1.0F, 0.0F, 0.0F, i % 2 == 0 ? 1.0F : -1.0F};
    }
    return v;
}

// Vertex 4 is never moved (an empty delta range).
Dense deltas() {
    Dense d;
    d.pos[0][0] = {0.0F, 1.0F, 0.0F};
    d.pos[0][1] = {0.0F, 2.0F, 0.0F};
    d.nrm[0][1] = {0.0F, 1.0F, 0.0F};
    d.pos[1][1] = {1.0F, 0.0F, 0.0F};
    d.tan[1][2] = {0.0F, 1.0F, 0.0F};
    d.pos[2][3] = {0.0F, 0.0F, 4.0F};
    d.nrm[2][3] = {1.0F, 0.0F, -1.0F};
    return d;
}

// The loader's layout (gltf/morph.cpp): non-zero deltas grouped by vertex.
void sparse(const Dense& d, std::vector<std::uint32_t>& offsets, std::vector<asset::MorphDelta>& out) {
    offsets.assign(1, 0U);
    for (std::size_t v = 0; v < k_vertices; ++v) {
        for (std::size_t t = 0; t < k_targets; ++t) {
            if (d.pos[t][v] == glm::vec3(0.0F) && d.nrm[t][v] == glm::vec3(0.0F) &&
                d.tan[t][v] == glm::vec3(0.0F)) {
                continue;
            }
            out.push_back({static_cast<std::uint32_t>(t), d.pos[t][v], d.nrm[t][v], d.tan[t][v]});
        }
        offsets.push_back(static_cast<std::uint32_t>(out.size()));
    }
}

// glTF 2.0 3.7.2.2 on the CPU, directions renormalized.
asset::Vertex reference(const asset::Vertex& v, const Dense& d, std::size_t i,
                        std::span<const float> w) {
    asset::Vertex out = v;
    glm::vec3 n = v.normal;
    glm::vec3 t = glm::vec3(v.tangent);
    for (std::size_t k = 0; k < k_targets; ++k) {
        out.position += w[k] * d.pos[k][i];
        n += w[k] * d.nrm[k][i];
        t += w[k] * d.tan[k][i];
    }
    out.normal = glm::normalize(n);
    out.tangent = glm::vec4(glm::normalize(t), v.tangent.w);
    return out;
}

std::expected<rhi::GpuBuffer, Error> storage(quat::test::GpuContext& g, const void* data,
                                             VkDeviceSize size) {
    return rhi::upload_device_buffer(g.allocator, g.transfer, data, size,
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                         VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
}

std::expected<rhi::GpuBuffer, Error> output(quat::test::GpuContext& g, VkDeviceSize size) {
    return g.allocator.create_buffer(size,
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                         VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                         VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                     VMA_MEMORY_USAGE_AUTO, 0);
}

// Compute storage writes -> the copy, then the copies into `dst`.
void copy_out(VkCommandBuffer cmd, std::span<const std::pair<VkBuffer, VkDeviceSize>> srcs,
              VkBuffer dst) {
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    mb.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
    VkDeviceSize at = 0;
    for (const auto& [src, size] : srcs) {
        const VkBufferCopy copy{0, at, size};
        vkCmdCopyBuffer(cmd, src, dst, 1, &copy);
        at += size;
    }
    quat::test::transfer_to_host_barrier(cmd);
}

constexpr std::array<float, k_targets> k_weights{0.5F, -0.25F, 2.0F};
constexpr std::array<float, k_targets> k_prev_weights{1.0F, 0.0F, 0.0F};

struct Morphed {
    std::array<asset::Vertex, k_vertices> vertices{};
    std::array<glm::vec4, k_vertices>     previous{};
    // The same mesh skinned after morphing (joint 0 translated, last frame's
    // joint the identity).
    std::array<asset::Vertex, k_vertices> skinned{};
    std::array<glm::vec4, k_vertices>     skinned_previous{};
};

constexpr glm::vec3 k_joint_offset{0.0F, 0.0F, 10.0F};

std::expected<Morphed, Error> run(quat::test::GpuContext& g) {
    const VkDevice vk = g.device.handle();
    auto morph = r::MorphPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!morph) return std::unexpected(morph.error());
    auto skin = r::SkinningPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!skin) return std::unexpected(skin.error());

    const auto verts = base();
    std::vector<std::uint32_t> offsets;
    std::vector<asset::MorphDelta> sparse_deltas;
    sparse(deltas(), offsets, sparse_deltas);
    std::array<asset::SkinVertex, k_vertices> skin_data{};
    for (auto& s : skin_data) s = {{0, 0, 0, 0}, {1, 0, 0, 0}}; // all on joint 0
    const std::array<glm::mat4, 1> joints{glm::translate(glm::mat4(1.0F), k_joint_offset)};
    const std::array<glm::mat4, 1> prev_joints{glm::mat4(1.0F)};

    constexpr VkDeviceSize vsize = sizeof(asset::Vertex) * k_vertices;
    constexpr VkDeviceSize psize = sizeof(glm::vec4) * k_vertices;
    auto vin = storage(g, verts.data(), vsize);
    auto off = storage(g, offsets.data(), offsets.size() * sizeof(std::uint32_t));
    auto del = storage(g, sparse_deltas.data(), sparse_deltas.size() * sizeof(asset::MorphDelta));
    auto w = storage(g, k_weights.data(), sizeof(k_weights));
    auto pw = storage(g, k_prev_weights.data(), sizeof(k_prev_weights));
    auto sk = storage(g, skin_data.data(), sizeof(skin_data));
    auto j = storage(g, joints.data(), sizeof(joints));
    auto pj = storage(g, prev_joints.data(), sizeof(prev_joints));
    auto morphed = output(g, vsize);
    auto morphed_prev = output(g, psize);
    auto skinned = output(g, vsize);
    auto skinned_prev = output(g, psize);
    for (auto* b : {&vin, &off, &del, &w, &pw, &sk, &j, &pj, &morphed, &morphed_prev, &skinned,
                    &skinned_prev}) {
        if (!*b) return std::unexpected(b->error());
    }
    auto readback = quat::test::host_readback_buffer(g.allocator, 2 * (vsize + psize));
    if (!readback) return std::unexpected(readback.error());

    r::MorphDispatch md;
    md.vertices_in = rhi::buffer_device_address(vk, *vin);
    md.vertices_in_size = vsize;
    md.offsets = rhi::buffer_device_address(vk, *off);
    md.offsets_size = offsets.size() * sizeof(std::uint32_t);
    md.deltas = rhi::buffer_device_address(vk, *del);
    md.deltas_size = sparse_deltas.size() * sizeof(asset::MorphDelta);
    md.weights = rhi::buffer_device_address(vk, *w);
    md.weights_size = sizeof(k_weights);
    md.prev_weights = rhi::buffer_device_address(vk, *pw);
    md.vertices_out = rhi::buffer_device_address(vk, *morphed);
    md.vertices_out_size = vsize;
    md.prev_positions_out = rhi::buffer_device_address(vk, *morphed_prev);
    md.prev_positions_out_size = psize;
    md.vertex_count = k_vertices;

    r::SkinDispatch sd;
    sd.vertices_in = md.vertices_out; // skin the morphed vertices
    sd.vertices_in_size = vsize;
    sd.skin = rhi::buffer_device_address(vk, *sk);
    sd.skin_size = sizeof(skin_data);
    sd.joints = rhi::buffer_device_address(vk, *j);
    sd.joints_size = sizeof(joints);
    sd.vertices_out = rhi::buffer_device_address(vk, *skinned);
    sd.vertices_out_size = vsize;
    sd.vertex_count = k_vertices;
    sd.prev_joints = rhi::buffer_device_address(vk, *pj);
    sd.prev_positions_out = rhi::buffer_device_address(vk, *skinned_prev);
    sd.prev_positions_out_size = psize;
    sd.prev_vertices_in = md.prev_positions_out;
    sd.prev_vertices_in_size = psize;

    std::expected<void, Error> morph_recorded;
    std::expected<void, Error> skin_recorded;
    const std::array<std::pair<VkBuffer, VkDeviceSize>, 4> srcs{{{morphed->handle(), vsize},
                                                                 {morphed_prev->handle(), psize},
                                                                 {skinned->handle(), vsize},
                                                                 {skinned_prev->handle(), psize}}};
    auto done = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
        morph_recorded = morph->record(cmd, {&md, 1}); // its barrier guards the skinning reads
        skin_recorded = skin->record(cmd, {&sd, 1});
        copy_out(cmd, srcs, readback->handle());
    });
    if (!morph_recorded) return std::unexpected(morph_recorded.error());
    if (!skin_recorded) return std::unexpected(skin_recorded.error());
    if (!done) return std::unexpected(done.error());
    if (auto inv = readback->invalidate_mapped(); !inv) return std::unexpected(inv.error());
    Morphed out;
    const auto* bytes = static_cast<const std::byte*>(readback->mapped());
    std::memcpy(out.vertices.data(), bytes, vsize);
    std::memcpy(out.previous.data(), bytes + vsize, psize);
    std::memcpy(out.skinned.data(), bytes + vsize + psize, vsize);
    std::memcpy(out.skinned_previous.data(), bytes + 2 * vsize + psize, psize);
    return out;
}

const std::expected<Morphed, Error>& result(quat::test::GpuContext& g) {
    static const std::expected<Morphed, Error> out = run(g);
    return out;
}

} // namespace

TEST(GpuMorph, VerticesMatchTheSpecReference) {
    QUAT_REQUIRE_GPU(g);
    const auto& out = result(*g);
    ASSERT_OK(out);
    const auto verts = base();
    const Dense d = deltas();
    for (std::size_t i = 0; i < k_vertices; ++i) {
        SCOPED_TRACE(i);
        const asset::Vertex want = reference(verts[i], d, i, k_weights);
        EXPECT_VEC_NEAR(out->vertices[i].position, want.position, 1e-5F);
        EXPECT_VEC_NEAR(out->vertices[i].normal, want.normal, 1e-5F);
        EXPECT_VEC_NEAR(glm::vec3(out->vertices[i].tangent), glm::vec3(want.tangent), 1e-5F);
        EXPECT_EQ(out->vertices[i].tangent.w, verts[i].tangent.w) << "handedness kept";
        EXPECT_EQ(out->vertices[i].uv, verts[i].uv);
    }
    EXPECT_EQ(out->vertices[4].position, verts[4].position) << "an unmoved vertex stays put";
}

TEST(GpuMorph, PreviousWeightsMorphThePreviousPositions) {
    QUAT_REQUIRE_GPU(g);
    const auto& out = result(*g);
    ASSERT_OK(out);
    const auto verts = base();
    const Dense d = deltas();
    for (std::size_t i = 0; i < k_vertices; ++i) {
        const glm::vec3 want = reference(verts[i], d, i, k_prev_weights).position;
        EXPECT_VEC_NEAR(glm::vec3(out->previous[i]), want, 1e-5F) << i;
    }
}

TEST(GpuMorph, SkinningSkinsTheMorphedVerticesAndTheirPreviousPositions) {
    QUAT_REQUIRE_GPU(g);
    const auto& out = result(*g);
    ASSERT_OK(out);
    for (std::size_t i = 0; i < k_vertices; ++i) {
        SCOPED_TRACE(i);
        // This frame: the joint's offset on the morphed position. Last
        // frame: the identity joint on last frame's morphed position.
        EXPECT_VEC_NEAR(out->skinned[i].position, out->vertices[i].position + k_joint_offset, 1e-4F);
        EXPECT_VEC_NEAR(glm::vec3(out->skinned_previous[i]), glm::vec3(out->previous[i]), 1e-4F);
    }
}
