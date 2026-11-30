#pragma once

// Read-back of CloudNoisePass's baked textures (R13.4), for tests that
// compare GPU passes against the CPU reference on the device's own texels.

#include <cstdint>
#include <cstring>
#include <expected>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/cloud_noise.hpp"
#include "engine/renderer/cloud_noise_pass.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"
#include "support/volume_readback.hpp"

namespace quat::test {

// Blocking read-back of an RGBA8 image level (2D or 3D; `extent` is that
// level's) idle in SHADER_READ_ONLY.
[[nodiscard]] inline std::expected<std::vector<glm::u8vec4>, engine::core::Error>
read_rgba8(quat::test::GpuContext& g, VkImage image, VkExtent3D extent, std::uint32_t mip = 0) {
    auto bytes = read_image_bytes(g, image, extent, 4, mip);
    if (!bytes) return std::unexpected(bytes.error());
    std::vector<glm::u8vec4> out(bytes->size() / 4);
    std::memcpy(out.data(), bytes->data(), bytes->size());
    return out;
}

// Every texture of `pass` (the detail's whole mip chain), read back as a
// cloud_noise::Volumes.
[[nodiscard]] inline std::expected<engine::renderer::cloud_noise::Volumes, engine::core::Error>
read_back_noise(GpuContext& g, const engine::renderer::CloudNoisePass& pass) {
    namespace cn = engine::renderer::cloud_noise;
    cn::Volumes v;
    const std::uint32_t b = cn::k_base_size;
    const std::uint32_t d = cn::k_detail_size;
    auto base = read_rgba8(g, pass.base_image(), {b, b, b});
    if (!base) return std::unexpected(base.error());
    auto detail = read_rgba8(g, pass.detail_image(), {d, d, d});
    if (!detail) return std::unexpected(detail.error());
    auto curl = read_rgba8(g, pass.curl_image(), {cn::k_curl_size, cn::k_curl_size, 1});
    if (!curl) return std::unexpected(curl.error());
    auto weather = read_rgba8(g, pass.weather_image(), {cn::k_weather_size, cn::k_weather_size, 1});
    if (!weather) return std::unexpected(weather.error());
    v.base = std::move(*base);
    v.detail = std::move(*detail);
    v.curl = std::move(*curl);
    v.weather = std::move(*weather);
    for (std::uint32_t m = 1; m < cn::k_detail_mips; ++m) {
        const std::uint32_t e = d >> m;
        auto level = read_rgba8(g, pass.detail_image(), {e, e, e}, m);
        if (!level) return std::unexpected(level.error());
        v.detail_mips.push_back(std::move(*level));
    }
    return v;
}

} // namespace quat::test
