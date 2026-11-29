#pragma once

// A MASK material whose coverage depends on its texture's mip level: the
// base-colour alpha is opaque in mips 0 and 1 and zero from mip 2 on, so a
// fragment is cut out exactly when its implicit-LOD sample reaches mip 2.
// With defined derivatives a surface seen at about one texel per pixel stays
// covered; undefined ones (a quad neighbour ended by OpKill, R9.4.2 /
// assets/shaders/lib/demote.slang) pick arbitrary mips and cut holes.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>

#include <glm/glm.hpp>

#include "engine/asset/asset_manager.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/texture_asset.hpp"
#include "engine/asset/texture_data.hpp"
#include "engine/core/error.hpp"
#include "support/gpu_context.hpp"

namespace quat::test::mip_alpha {

inline constexpr std::uint32_t k_size = 64;

// The RGBA8 chain: white, alpha 255 in levels 0-1 and 0 below.
[[nodiscard]] inline engine::asset::TextureData mip_cut_texture() {
    engine::asset::TextureData t;
    t.width = k_size;
    t.height = k_size;
    t.color_space = engine::asset::TextureColorSpace::srgb;
    std::uint64_t total = 0;
    for (std::uint32_t s = k_size; s >= 1; s /= 2) total += std::uint64_t{s} * s * 4;
    t.pixels = engine::asset::PixelBuffer::allocate(static_cast<std::size_t>(total));
    std::uint64_t offset = 0;
    std::uint32_t level = 0;
    for (std::uint32_t s = k_size; s >= 1; s /= 2, ++level) {
        const std::uint64_t bytes = std::uint64_t{s} * s * 4;
        t.levels.push_back({offset, bytes, s, s});
        std::byte* p = t.pixels.data() + offset;
        for (std::uint64_t i = 0; i < bytes; i += 4) {
            p[i] = p[i + 1] = p[i + 2] = std::byte{255};
            p[i + 3] = level < 2 ? std::byte{255} : std::byte{0};
        }
        offset += bytes;
    }
    return t;
}

// A green MASK material (cutoff 0.5) sampling mip_cut_texture, its texture
// held by `assets`.
[[nodiscard]] inline std::expected<engine::asset::MaterialAsset, engine::core::Error>
mip_cut_material(GpuContext& g, engine::asset::AssetManager& assets) {
    namespace a = engine::asset;
    const auto texture = assets.load<a::TextureAsset>("test/mip_cut", [&](const auto&) {
        return a::upload_texture_data(mip_cut_texture(), g.allocator, g.transfer);
    });
    if (!texture.is_loaded()) return std::unexpected(engine::core::Error{"mip_cut texture"});
    a::PbrMaterialParams params;
    params.base_color_factor = {0.1F, 0.8F, 0.1F, 1.0F};
    params.metallic_factor = 0.0F;
    params.roughness_factor = 1.0F;
    params.alpha_cutoff = 0.5F;
    params.flags = a::material_has_base_color | a::material_alpha_mask;
    a::MaterialTextures textures;
    textures.base_color = texture;
    return a::upload_material(params, std::move(textures), g.allocator, g.transfer);
}

} // namespace quat::test::mip_alpha
