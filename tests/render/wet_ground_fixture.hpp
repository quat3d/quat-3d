#pragma once

// A terrain tile for the standing-water GPU tests (R14.1): R32F heights
// (flat at y = 0 unless a height function is given) and an RGBA8 attribute
// image (r = concavity * 0.5 + 0.5, g = flow) as TerrainAttributeBaker writes
// it, plus the CPU side of sampling them the way lib/standing_water.slang
// does (texel i at i * size / (res - 1), bilinear; the geometric normal by
// central differences one texel to each side, terrain_tile_normal).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <functional>
#include <span>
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
    std::vector<float>         heights_m; // the height image (row-major)

    // Texel-space position of world `xz` (clamped to the tile).
    [[nodiscard]] glm::vec2 texel_of(glm::vec2 xz) const {
        const auto res = static_cast<float>(tile.resolution);
        return glm::clamp((xz - tile.origin_xz) / tile.size_m, 0.0F, 1.0F) * (res - 1.0F);
    }
    [[nodiscard]] bool contains(glm::vec2 xz) const {
        const glm::vec2 local = xz - tile.origin_xz;
        return local.x >= 0.0F && local.y >= 0.0F && local.x <= tile.size_m &&
               local.y <= tile.size_m;
    }
    // Bilinear height (world y) at texel-space `t`, clamped to the edge.
    [[nodiscard]] float height_at_texel(glm::vec2 t) const {
        const int last = static_cast<int>(tile.resolution) - 1;
        t = glm::clamp(t, glm::vec2(0.0F), glm::vec2(static_cast<float>(last)));
        const glm::ivec2 i0 = glm::min(glm::ivec2(glm::floor(t)), glm::ivec2(last - 1));
        const glm::vec2 f = t - glm::vec2(i0);
        const auto h = [&](int x, int z) {
            return heights_m[static_cast<std::size_t>(z) * tile.resolution + static_cast<std::size_t>(x)];
        };
        return tile.base_y + glm::mix(glm::mix(h(i0.x, i0.y), h(i0.x + 1, i0.y), f.x),
                                      glm::mix(h(i0.x, i0.y + 1), h(i0.x + 1, i0.y + 1), f.x), f.y);
    }
    [[nodiscard]] float height(glm::vec2 xz) const { return height_at_texel(texel_of(xz)); }
    // terrain_tile_normal: central differences one texel to each side.
    [[nodiscard]] glm::vec3 normal(glm::vec2 xz) const {
        const glm::vec2 t = texel_of(xz);
        const float mpt = tile.size_m / static_cast<float>(tile.resolution - 1);
        const float hl = height_at_texel(t - glm::vec2(1.0F, 0.0F));
        const float hr = height_at_texel(t + glm::vec2(1.0F, 0.0F));
        const float hd = height_at_texel(t - glm::vec2(0.0F, 1.0F));
        const float hu = height_at_texel(t + glm::vec2(0.0F, 1.0F));
        return glm::normalize(glm::vec3(hl - hr, 2.0F * mpt, hd - hu));
    }

    // The attributes at world `xz` (the tile's bilinear filter on the unorm8
    // texels), as GroundWater on the terrain.
    [[nodiscard]] engine::renderer::standing_water::GroundWater ground(glm::vec2 xz) const {
        const auto res = static_cast<float>(tile.resolution);
        const glm::vec2 t = texel_of(xz);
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

// `attributes(xz)` -> (concavity -1..1, flow 0..1) at each texel's world XZ;
// `heights(xz)` -> the texel's height (m), flat at 0 when empty.
[[nodiscard]] inline std::expected<WaterTile, engine::core::Error>
make_water_tile(GpuContext& g, glm::vec2 origin, float size, std::uint32_t res,
                const std::function<glm::vec2(glm::vec2)>& attributes,
                const std::function<float(glm::vec2)>& heights = {}) {
    namespace rhi = engine::rhi;
    WaterTile t;
    t.heights_m.assign(static_cast<std::size_t>(res) * res, 0.0F);
    float lo = 0.0F;
    float hi = 0.0F;
    if (heights) {
        for (std::uint32_t z = 0; z < res; ++z) {
            for (std::uint32_t x = 0; x < res; ++x) {
                const float h = heights(origin + glm::vec2(x, z) * size / static_cast<float>(res - 1));
                t.heights_m[static_cast<std::size_t>(z) * res + x] = h;
                lo = std::min(lo, h);
                hi = std::max(hi, h);
            }
        }
    }
    auto h = rhi::upload_device_image(g.allocator, g.transfer, t.heights_m.data(),
                                      t.heights_m.size() * sizeof(float), {res, res},
                                      VK_FORMAT_R32_SFLOAT);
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
    t.tile.min_height = lo;
    t.tile.max_height = hi;
    t.tile.resolution = res;
    return t;
}

// What the ground says about water at `xz` over several tiles, as the
// shaders pick them: the first tile (in binding order) containing the point.
// Off every tile: no ground water (the noise field).
[[nodiscard]] inline engine::renderer::standing_water::GroundWater
ground_over(std::span<const WaterTile* const> tiles, glm::vec2 xz) {
    for (const WaterTile* t : tiles) {
        if (t->contains(xz)) return t->ground(xz);
    }
    return {};
}

} // namespace quat::test
