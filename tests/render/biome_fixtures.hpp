#pragma once

// Shared by the GPU biome tests (biome_place_pass_gpu_test.cpp,
// biome_arena_gpu_test.cpp): 2x2 terrain tiles with a bumpy, ridged ground
// (one a vista tile with erosion fields), a two-recipe biome, and buffer
// read-back.

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>
#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/renderer/biome_place_pass.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "engine/scene/biome.hpp"
#include "engine/scene/biome_place.hpp"
#include "engine/terrain/heightmap.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"

namespace quat::test::biome {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace s = engine::scene;
namespace t = engine::terrain;

inline constexpr std::uint32_t k_res = 129;
inline constexpr float         k_size = 256.0F; // 2 m texels

inline float ground(std::int32_t gx, std::int32_t gz) {
    const auto h = static_cast<std::uint32_t>(gx * 73856093 ^ gz * 19349663);
    const float bump = static_cast<float>((h >> 9U) % 32U) * 0.125F;
    const float ridge = static_cast<float>(std::abs(((gx - gz) % 40 + 40) % 40 - 20)) * 0.75F;
    return static_cast<float>(gz) * 0.25F + ridge + bump;
}

inline t::Heightmap make_tile(std::int32_t tx, std::int32_t tz, bool fields) {
    t::Heightmap m;
    m.resolution = k_res;
    m.tile_size_m = k_size;
    m.heights.resize(static_cast<std::size_t>(k_res) * k_res);
    const auto o = static_cast<std::int32_t>(k_res - 1);
    for (std::uint32_t z = 0; z < k_res; ++z) {
        for (std::uint32_t x = 0; x < k_res; ++x) {
            m.heights[z * k_res + x] = ground(tx * o + static_cast<std::int32_t>(x), tz * o + static_cast<std::int32_t>(z));
        }
    }
    if (fields) {
        m.fields.resolution = k_res;
        m.fields.texels.resize(static_cast<std::size_t>(k_res) * k_res * 4);
        for (std::size_t i = 0; i < m.fields.texels.size(); ++i) {
            m.fields.texels[i] = static_cast<std::uint16_t>((i * 2654435761U) >> 16U);
        }
    }
    return m;
}

inline s::Biome biome() {
    s::Biome b;
    b.seed = 4;
    s::BiomeRecipe trees;
    trees.name = "trees";
    trees.density = 0.03F;
    trees.priority = 1;
    trees.clearance_m = 4.0F;
    trees.range_m = 260.0F;
    trees.slope = {.enabled = true, .min = 0.0F, .max = 40.0F, .soft = 5.0F};
    trees.scale_range = {0.9F, 1.3F};
    s::BiomeRecipe shrubs;
    shrubs.name = "shrubs";
    shrubs.density = 0.3F;
    shrubs.range_m = 150.0F;
    shrubs.flow = {.enabled = true, .min = 0.0F, .max = 0.7F, .soft = 0.2F};
    shrubs.cluster = {.scale_m = 12.0F, .strength = 0.5F};
    shrubs.align_to_normal = 0.5F;
    b.recipes = {trees, shrubs};
    return b;
}

struct Tiles {
    std::vector<t::Heightmap>       maps;
    std::vector<s::BiomeGround>     ground;
    std::vector<rhi::GpuImage>      images;
    std::vector<rhi::ImageView>     views;
    std::vector<r::BiomePlaceTile>  gpu;
};

// 2x2 tiles of 256 m around the origin; one is a vista tile with fields.
inline Tiles make_tiles(quat::test::GpuContext& g) {
    Tiles out;
    for (std::int32_t tz = -1; tz < 1; ++tz) {
        for (std::int32_t tx = -1; tx < 1; ++tx) out.maps.push_back(make_tile(tx, tz, tx == 0 && tz == -1));
    }
    for (std::size_t i = 0; i < out.maps.size(); ++i) {
        const t::Heightmap& m = out.maps[i];
        const glm::vec3 origin(static_cast<float>(static_cast<int>(i % 2) - 1) * k_size, 2.0F,
                               static_cast<float>(static_cast<int>(i / 2) - 1) * k_size);
        out.ground.push_back({&m, origin});
        r::BiomePlaceTile tile;
        tile.origin = origin;
        tile.size_m = m.tile_size_m;
        tile.resolution = m.resolution;
        tile.revision = 100 + i;
        auto img = rhi::upload_device_image(g.allocator, g.transfer, m.heights.data(), m.heights.size() * sizeof(float),
                                            {k_res, k_res}, VK_FORMAT_R32_SFLOAT);
        EXPECT_TRUE(img.has_value());
        auto view = rhi::create_image_view(g.device.handle(), img->handle(), VK_FORMAT_R32_SFLOAT);
        EXPECT_TRUE(view.has_value());
        tile.heights = view->handle();
        out.images.push_back(std::move(*img));
        out.views.push_back(std::move(*view));
        if (m.fields.valid()) {
            auto fimg = rhi::upload_device_image(g.allocator, g.transfer, m.fields.texels.data(),
                                                 m.fields.texels.size() * sizeof(std::uint16_t), {k_res, k_res},
                                                 VK_FORMAT_R16G16B16A16_UNORM);
            EXPECT_TRUE(fimg.has_value());
            auto fview = rhi::create_image_view(g.device.handle(), fimg->handle(), VK_FORMAT_R16G16B16A16_UNORM);
            EXPECT_TRUE(fview.has_value());
            tile.fields = fview->handle();
            out.images.push_back(std::move(*fimg));
            out.views.push_back(std::move(*fview));
        }
        out.gpu.push_back(tile);
    }
    return out;
}


// The whole of a device buffer written by compute passes, as `T`s.
template <typename T>
std::vector<T> read_buffer(quat::test::GpuContext& g, const rhi::GpuBuffer& buffer) {
    const VkDeviceSize bytes = buffer.size();
    auto host = g.allocator.create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO,
                                          VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                              VMA_ALLOCATION_CREATE_MAPPED_BIT);
    EXPECT_TRUE(host.has_value());
    EXPECT_TRUE(quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) {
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
                    const VkBufferCopy region{0, 0, bytes};
                    vkCmdCopyBuffer(cmd, buffer.handle(), host->handle(), 1, &region);
                    VkMemoryBarrier2 hb{};
                    hb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
                    hb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
                    hb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                    hb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
                    hb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
                    dep.pMemoryBarriers = &hb;
                    vkCmdPipelineBarrier2(cmd, &dep);
                }).has_value());
    EXPECT_TRUE(host->invalidate_mapped().has_value());
    std::vector<T> out(bytes / sizeof(T));
    std::memcpy(out.data(), host->mapped(), out.size() * sizeof(T));
    return out;
}

} // namespace quat::test::biome
