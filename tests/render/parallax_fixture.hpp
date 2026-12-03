#pragma once

// Shared fixture of the parallax occlusion GPU tests (R28,
// parallax_gpu_test.cpp and parallax_shadow_gpu_test.cpp): a 2 m quad in the
// plane z = 0 facing +z with uv = ((x + 1) / 2, (1 - y) / 2), a height map
// whose height is a smooth wave along u (four periods), the CPU's filtered
// copy of that wave, and a MASK texture of stripes along u.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <numbers>

#include <glm/glm.hpp>

#include "engine/asset/mesh_asset.hpp"
#include "engine/asset/texture_data.hpp"
#include "engine/core/error.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace quat::test::parallax {

inline constexpr std::uint32_t k_tex = 64;
inline constexpr float k_quad_m = 2.0F; // the quad spans 1 uv over 2 m

// Height along u: a smooth wave, four periods across the texture.
[[nodiscard]] inline float wave(float u) {
    return 0.5F + 0.5F * std::sin(2.0F * std::numbers::pi_v<float> * 4.0F * u);
}

// A k_tex x k_tex RGBA8 texture whose texel (x, y) is `value(u)` at the
// texel centre's u, in every channel (rgb) and in alpha when `in_alpha`.
template <class F>
[[nodiscard]] engine::asset::TextureData u_texture(F value, bool in_alpha) {
    engine::asset::TextureData t;
    t.width = k_tex;
    t.height = k_tex;
    t.color_space = engine::asset::TextureColorSpace::linear;
    t.pixels = engine::asset::PixelBuffer::allocate(std::size_t{k_tex} * k_tex * 4);
    std::byte* p = t.pixels.data();
    for (std::uint32_t y = 0; y < k_tex; ++y) {
        for (std::uint32_t x = 0; x < k_tex; ++x) {
            const float h = value((static_cast<float>(x) + 0.5F) / static_cast<float>(k_tex));
            const auto v = static_cast<std::uint8_t>(std::lround(h * 255.0F));
            std::byte* px = p + (std::size_t{y} * k_tex + x) * 4;
            px[0] = px[1] = px[2] = std::byte{in_alpha ? std::uint8_t{255} : v};
            px[3] = std::byte{in_alpha ? v : std::uint8_t{255}};
        }
    }
    return t;
}

[[nodiscard]] inline engine::asset::TextureData wave_texture() {
    return u_texture(wave, false);
}

// The CPU's filtered height at u: the texture's bilinear wave (repeat).
[[nodiscard]] inline float sampled_wave(float u) {
    const float x = u * static_cast<float>(k_tex) - 0.5F;
    const float x0 = std::floor(x);
    const float w = x - x0;
    const auto texel = [](float i) {
        const float wrapped =
            i - static_cast<float>(k_tex) * std::floor(i / static_cast<float>(k_tex));
        return std::round(wave((wrapped + 0.5F) / static_cast<float>(k_tex)) * 255.0F) / 255.0F;
    };
    return texel(x0) * (1.0F - w) + texel(x0 + 1.0F) * w;
}

// MASK stripes along u: opaque (alpha 1) where floor(u x 8) is even, cut
// out (alpha 0) where it is odd; stripes 8 texels (1/8 uv, 25 cm) wide.
inline constexpr float k_stripes_per_uv = 8.0F;
[[nodiscard]] inline bool stripe_opaque(float u) {
    const float s = std::floor(u * k_stripes_per_uv);
    return s - 2.0F * std::floor(s * 0.5F) < 0.5F;
}
// Distance in u to the nearest stripe edge (the filtered alpha crosses the
// cutoff there).
[[nodiscard]] inline float stripe_edge_distance(float u) {
    const float f = u * k_stripes_per_uv - std::floor(u * k_stripes_per_uv);
    return std::min(f, 1.0F - f) / k_stripes_per_uv;
}
[[nodiscard]] inline engine::asset::TextureData stripe_texture() {
    return u_texture([](float u) { return stripe_opaque(u) ? 1.0F : 0.0F; }, true);
}

// The quad z = 0, x, y in [-1, 1] m, uv = (x + 1) / 2, (1 - y) / 2, facing +z.
[[nodiscard]] inline std::expected<engine::asset::MeshAsset, engine::core::Error>
upload_wave_quad(GpuContext& g) {
    std::array<engine::asset::Vertex, 4> v{};
    const std::array<glm::vec2, 4> corners{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
    for (std::size_t i = 0; i < 4; ++i) {
        v[i].position = {corners[i] * (k_quad_m * 0.5F), 0.0F};
        v[i].normal = {0.0F, 0.0F, 1.0F};
        v[i].uv = {(corners[i].x + 1.0F) * 0.5F, (1.0F - corners[i].y) * 0.5F};
        v[i].tangent = {1.0F, 0.0F, 0.0F, 1.0F};
    }
    const std::array<std::uint32_t, 6> idx{0, 1, 2, 0, 2, 3};
    return upload_mesh(g, v, idx);
}

} // namespace quat::test::parallax
