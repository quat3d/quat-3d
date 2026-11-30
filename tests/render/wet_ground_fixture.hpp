#pragma once

// A terrain tile for the standing-water GPU tests (R14.1): flat heights at
// y = 0 and an RGBA8 attribute image (r = concavity * 0.5 + 0.5, g = flow) as
// TerrainAttributeBaker writes it, plus the CPU side of sampling it the way
// lib/standing_water.slang does (texel i at i * size / (res - 1), bilinear).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <functional>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/standing_water.hpp"
#include "engine/renderer/terrain_height_source.hpp"
#include "engine/rhi/device.hpp"
#include "engine/rhi/gpu_allocator.hpp"
#include "support/gpu_context.hpp"

namespace quat::test {

struct WaterTile {
    engine::rhi::GpuImage  heights;
    engine::rhi::ImageView heights_view;
    engine::rhi::GpuImage  attributes;
    engine::rhi::ImageView attributes_view;
    engine::renderer::TerrainHeightTile tile;
    std::vector<std::uint32_t> texels; // the attribute image (RGBA8, row-major)

    // The attributes at world `xz` (the tile's bilinear filter on the unorm8
    // texels), as GroundWater on the terrain.
    [[nodiscard]] engine::renderer::standing_water::GroundWater ground(glm::vec2 xz) const {
        const auto res = static_cast<float>(tile.resolution);
        const glm::vec2 t = glm::clamp((xz - tile.origin_xz) / tile.size_m, 0.0F, 1.0F) * (res - 1.0F);
        const glm::ivec2 i0 = glm::min(glm::ivec2(glm::floor(t)), glm::ivec2(static_cast<int>(res) - 2));
        const glm::vec2 f = t - glm::vec2(i0);
        const auto at = [&](int x, int z) {
            const std::uint32_t v = texels[static_cast<std::size_t>(z) * tile.resolution +
                                           static_cast<std::size_t>(x)];
            return glm::vec2(static_cast<float>(v & 0xFFU), static_cast<float>((v >> 8) & 0xFFU)) /
                   255.0F;
        };
        const glm::vec2 a = glm::mix(glm::mix(at(i0.x, i0.y), at(i0.x + 1, i0.y), f.x),
                                     glm::mix(at(i0.x, i0.y + 1), at(i0.x + 1, i0.y + 1), f.x), f.y);
        return engine::renderer::standing_water::from_attributes(a, 1.0F);
    }
};

// `attributes(xz)` -> (concavity -1..1, flow 0..1) at each texel's world XZ.
[[nodiscard]] inline std::expected<WaterTile, engine::core::Error>
make_water_tile(GpuContext& g, glm::vec2 origin, float size, std::uint32_t res,
                const std::function<glm::vec2(glm::vec2)>& attributes) {
    namespace rhi = engine::rhi;
    WaterTile t;
    const std::vector<float> flat(static_cast<std::size_t>(res) * res, 0.0F);
    auto h = rhi::upload_device_image(g.allocator, g.transfer, flat.data(),
                                      flat.size() * sizeof(float), {res, res}, VK_FORMAT_R32_SFLOAT);
    if (!h) return std::unexpected(h.error());
    t.heights = std::move(*h);
    auto hv = rhi::create_image_view(g.device.handle(), t.heights.handle(), VK_FORMAT_R32_SFLOAT);
    if (!hv) return std::unexpected(hv.error());
    t.heights_view = std::move(*hv);

    t.texels.resize(static_cast<std::size_t>(res) * res);
    for (std::uint32_t z = 0; z < res; ++z) {
        for (std::uint32_t x = 0; x < res; ++x) {
            const glm::vec2 xz = origin + glm::vec2(x, z) * size / static_cast<float>(res - 1);
            const glm::vec2 a = attributes(xz);
            const auto unorm = [](float v) {
                return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0F, 1.0F) * 255.0F));
            };
            t.texels[static_cast<std::size_t>(z) * res + x] =
                unorm(a.x * 0.5F + 0.5F) | (unorm(a.y) << 8) | 0xFF000000U;
        }
    }
    auto a = rhi::upload_device_image(g.allocator, g.transfer, t.texels.data(),
                                      t.texels.size() * sizeof(std::uint32_t), {res, res},
                                      VK_FORMAT_R8G8B8A8_UNORM);
    if (!a) return std::unexpected(a.error());
    t.attributes = std::move(*a);
    auto av = rhi::create_image_view(g.device.handle(), t.attributes.handle(),
                                     VK_FORMAT_R8G8B8A8_UNORM);
    if (!av) return std::unexpected(av.error());
    t.attributes_view = std::move(*av);

    t.tile.view = t.heights_view.handle();
    t.tile.attributes = t.attributes_view.handle();
    t.tile.origin_xz = origin;
    t.tile.size_m = size;
    t.tile.base_y = 0.0F;
    t.tile.min_height = 0.0F;
    t.tile.max_height = 0.0F;
    t.tile.resolution = res;
    return t;
}

} // namespace quat::test
