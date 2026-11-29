#pragma once

// Host-side views of AtmospherePass's LUTs for checking them against the CPU
// reference (engine/renderer/atmosphere_reference.hpp; R27.4):
//
//   auto light = quat::test::read_light_field(*g, pass);   // device LUTs
//   auto sky = quat::test::read_skyview(*g, pass);         // decoded
//   auto err = quat::test::skyview_error(*sky, *light, medium, radius, sun,
//                                        zenith, azimuth);
//
// Driving the reference with the device's own read-back LUTs isolates the
// sky-view march (and its mapping) from the LUT bakes, so the bound is the
// storage and step precision.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <vulkan/vulkan.h>

#include "engine/core/error.hpp"
#include "engine/renderer/atmosphere_pass.hpp"
#include "engine/renderer/atmosphere_reference.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace quat::test {

// A read-back LUT, sampled bilinearly with clamp-to-edge like the device's
// sampler.
struct HostLut {
    std::vector<glm::vec4> texels;
    VkExtent2D             extent{};

    [[nodiscard]] glm::vec3 sample(glm::vec2 uv) const {
        const glm::vec2 p = uv * glm::vec2(extent.width, extent.height) - 0.5F;
        const glm::vec2 f = p - glm::floor(p);
        const auto at = [&](int x, int y) {
            x = std::clamp(x, 0, static_cast<int>(extent.width) - 1);
            y = std::clamp(y, 0, static_cast<int>(extent.height) - 1);
            return glm::vec3(texels[static_cast<std::size_t>(y) * extent.width + x]);
        };
        const int x0 = static_cast<int>(std::floor(p.x));
        const int y0 = static_cast<int>(std::floor(p.y));
        return glm::mix(glm::mix(at(x0, y0), at(x0 + 1, y0), f.x),
                        glm::mix(at(x0, y0 + 1), at(x0 + 1, y0 + 1), f.x), f.y);
    }

    [[nodiscard]] glm::vec3 texel(std::uint32_t x, std::uint32_t y) const {
        return glm::vec3(texels[static_cast<std::size_t>(y) * extent.width + x]);
    }
};

// The device's transmittance, multiple-scattering and sky irradiance LUTs as
// the reference's light field (lib/atmosphere.slang's mappings).
[[nodiscard]] inline std::expected<engine::renderer::atmosphere_ref::LightField, engine::core::Error>
read_light_field(GpuContext& g, const engine::renderer::AtmospherePass& pass) {
    namespace r = engine::renderer;
    namespace ref = engine::renderer::atmosphere_ref;
    constexpr VkExtent2D te = r::AtmospherePass::transmittance_extent;
    constexpr VkExtent2D me = r::AtmospherePass::multiscatter_extent;
    constexpr VkExtent2D ie = r::AtmospherePass::sky_irradiance_extent;
    auto t = read_rgba16f(g, pass.transmittance_image(), 0, 0, te.width, te.height);
    if (!t) return std::unexpected(t.error());
    auto m = read_rgba16f(g, pass.multiscatter_image(), 0, 0, me.width, me.height);
    if (!m) return std::unexpected(m.error());
    auto i = read_rgba32f(g, pass.sky_irradiance_image(), 0, 0, ie.width, ie.height);
    if (!i) return std::unexpected(i.error());
    const HostLut trans{std::move(*t), te};
    const HostLut multi{std::move(*m), me};
    ref::LightField f;
    f.transmittance = [trans](float rr, float mu) {
        return trans.sample(ref::transmittance_uv(rr, mu));
    };
    f.multiscatter = [multi](float rr, float mu) {
        return multi.sample(ref::multiscatter_uv(rr, mu));
    };
    // sample_sky_irradiance: geometric interpolation over mu in [-0.5, 1].
    f.sky_irradiance = [irr = std::move(*i)](float mu) {
        const float n = static_cast<float>(irr.size() - 1);
        const float x = std::clamp((mu + 0.5F) / 1.5F, 0.0F, 1.0F) * n;
        const auto i0 = std::min(static_cast<std::size_t>(x), irr.size() - 2);
        const float w = x - static_cast<float>(i0);
        const glm::vec3 a = glm::max(glm::vec3(irr[i0]), glm::vec3(1e-30F));
        const glm::vec3 b = glm::max(glm::vec3(irr[i0 + 1]), glm::vec3(1e-30F));
        return glm::exp2(glm::mix(glm::log2(a), glm::log2(b), w));
    };
    return f;
}

// The sky-view LUT, decoded (lib/atmosphere.slang decode_skyview: rgb x 2^a,
// a constant over the image — an error if it is not).
[[nodiscard]] inline std::expected<HostLut, engine::core::Error>
read_skyview(GpuContext& g, const engine::renderer::AtmospherePass& pass) {
    constexpr VkExtent2D e = engine::renderer::AtmospherePass::skyview_extent;
    auto texels = read_rgba16f(g, pass.skyview_image(), 0, 0, e.width, e.height);
    if (!texels) return std::unexpected(texels.error());
    const float log_inv_scale = (*texels)[0].a;
    for (glm::vec4& t : *texels) {
        if (t.a != log_inv_scale) {
            return std::unexpected(engine::core::Error{"sky-view LUT: alpha (scale) not constant"});
        }
        t = glm::vec4(glm::vec3(t) * std::exp2(t.a), 0.0F);
    }
    return HostLut{std::move(*texels), e};
}

// lib/atmosphere.slang's sky-view uv for a view zenith angle and azimuth
// from the sun (radians) seen from radius `r` (km).
[[nodiscard]] inline glm::vec2 skyview_uv(float view_zenith, float azimuth, float r) {
    const float pi = glm::pi<float>();
    const float zh = pi * 0.5F + std::acos(std::clamp(
                                     engine::renderer::atmosphere_ground_radius_km / r, -1.0F, 1.0F));
    float v = 0.0F;
    if (view_zenith < zh) {
        v = 0.5F * (1.0F - std::sqrt(std::clamp(1.0F - view_zenith / zh, 0.0F, 1.0F)));
    } else {
        v = 0.5F + 0.5F * std::sqrt(std::clamp((view_zenith - zh) / (pi - zh), 0.0F, 1.0F));
    }
    return {azimuth / pi, v};
}

// The direction of sky-view texel (x, y)'s centre (lib/atmosphere.slang
// skyview_params_from_uv) seen from radius `r` (km): zenith angle and
// azimuth from the sun, radians.
[[nodiscard]] inline glm::vec2 skyview_texel_direction(std::uint32_t x, std::uint32_t y, float r) {
    constexpr VkExtent2D e = engine::renderer::AtmospherePass::skyview_extent;
    const float pi = glm::pi<float>();
    const glm::vec2 uv((static_cast<float>(x) + 0.5F) / static_cast<float>(e.width),
                       (static_cast<float>(y) + 0.5F) / static_cast<float>(e.height));
    const float zh = pi * 0.5F + std::acos(std::clamp(
                                     engine::renderer::atmosphere_ground_radius_km / r, -1.0F, 1.0F));
    float zenith = 0.0F;
    if (uv.y < 0.5F) {
        const float c = 1.0F - uv.y * 2.0F;
        zenith = (1.0F - c * c) * zh;
    } else {
        const float c = uv.y * 2.0F - 1.0F;
        zenith = zh + c * c * (pi - zh);
    }
    return {zenith, uv.x * pi};
}

// Zenith angle (radians) of the horizon seen from radius `r` (km).
[[nodiscard]] inline float horizon_zenith(float r) {
    return glm::pi<float>() * 0.5F +
           std::acos(std::clamp(engine::renderer::atmosphere_ground_radius_km / r, -1.0F, 1.0F));
}

struct SkyViewCheck {
    glm::vec3 got{0.0F};
    glm::vec3 want{0.0F};
    float     error = 0.0F; // max channel |got - want| / max channel of want
};

// The reference along (zenith, azimuth) for a LUT computed from radius `r`
// with the sun at world direction `sun`, against `got`.
[[nodiscard]] inline SkyViewCheck
skyview_check(const glm::vec3& got, const engine::renderer::atmosphere_ref::LightField& light,
              const engine::renderer::AtmosphereMediumGpu& medium, float r, const glm::vec3& sun,
              float zenith, float azimuth, int steps = 4000) {
    // The LUT's frame: the sun's azimuth is +X.
    const glm::vec3 sun_local(std::sqrt(std::max(1.0F - sun.y * sun.y, 0.0F)), sun.y, 0.0F);
    const glm::vec3 dir(std::sin(zenith) * std::cos(azimuth), std::cos(zenith),
                        std::sin(zenith) * std::sin(azimuth));
    SkyViewCheck c;
    c.want = engine::renderer::atmosphere_ref::integrate_sky_ray(medium, r, dir, sun_local, light,
                                                                 steps);
    c.got = got;
    const float scale = std::max(c.want.r, std::max(c.want.g, c.want.b));
    const glm::vec3 d = glm::abs(c.got - c.want) / std::max(scale, 1e-30F);
    c.error = std::max(d.r, std::max(d.g, d.b));
    return c;
}

// One sky-view direction (zenith angle, azimuth from the sun), sampled
// bilinearly from the LUT as the shaders do, checked against
// atmosphere_ref::integrate_sky_ray at `steps` steps.
[[nodiscard]] inline SkyViewCheck
skyview_error(const HostLut& lut, const engine::renderer::atmosphere_ref::LightField& light,
              const engine::renderer::AtmosphereMediumGpu& medium, float r, const glm::vec3& sun,
              float zenith, float azimuth, int steps = 4000) {
    return skyview_check(lut.sample(skyview_uv(zenith, azimuth, r)), light, medium, r, sun, zenith,
                         azimuth, steps);
}

} // namespace quat::test
