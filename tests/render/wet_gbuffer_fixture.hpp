#pragma once

// Harness for the wet-GBuffer GPU tests (R14.1, wet_gbuffer_test.cpp): views,
// test geometry (with a CPU ray caster for the expected world points), and
// rendering a scene's standing-water mask or its lit frame through the
// passes the frame uses (MeshPass, WeatherGBufferPass, Hi-Z, SSR, lighting).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/hdr_decode.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/hdri_environment.hpp"
#include "engine/renderer/hiz_pass.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/ssr_pass.hpp"
#include "engine/renderer/standing_water.hpp"
#include "engine/renderer/weather_gbuffer_pass.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/wet_ground_fixture.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace quat::test::wet {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace sw = engine::renderer::standing_water;
using engine::core::Error;
using quat::test::HostImage;
using quat::test::WaterTile;

inline constexpr VkExtent2D k_extent{64, 64};
inline constexpr float k_soaked = 1.0F; // wetness: puddle level 0.45

// ---------------------------------------------------------------------------
// Views

struct View {
    glm::mat4 view_proj{1.0F};
    glm::vec3 camera{0.0F};
};

// Straight down over x, z in [-half, half] (clip.x = x / half, clip.y =
// z / half, depth = 0.5 + y / 100), the camera `height` above the origin.
inline View top_down(float half, float height = 50.0F) {
    glm::mat4 m(0.0F);
    m[0] = {1.0F / half, 0.0F, 0.0F, 0.0F};
    m[1] = {0.0F, 0.0F, 0.01F, 0.0F};
    m[2] = {0.0F, 1.0F / half, 0.0F, 0.0F};
    m[3] = {0.0F, 0.0F, 0.5F, 1.0F};
    return {m, {0.0F, height, 0.0F}};
}

inline View perspective(glm::vec3 eye, glm::vec3 target, float fov_deg = 60.0F) {
    const glm::mat4 view = glm::lookAt(eye, target, {0.0F, 1.0F, 0.0F});
    glm::mat4 proj = glm::perspective(glm::radians(fov_deg), 1.0F, 0.05F, 200.0F);
    proj[1][1] *= -1.0F; // Vulkan clip space (y down), as the engine's cameras
    return {proj * view, eye};
}

// The world ray through pixel (x, y)'s centre.
struct Ray {
    glm::vec3 origin;
    glm::vec3 dir;
};
inline Ray pixel_ray(const View& v, std::uint32_t x, std::uint32_t y) {
    const glm::vec2 ndc = (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5F) /
                              glm::vec2(k_extent.width, k_extent.height) * 2.0F -
                          1.0F;
    const glm::mat4 inv = glm::inverse(v.view_proj);
    glm::vec4 a = inv * glm::vec4(ndc, 0.0F, 1.0F);
    glm::vec4 b = inv * glm::vec4(ndc, 1.0F, 1.0F);
    a /= a.w;
    b /= b.w;
    return {glm::vec3(a), glm::normalize(glm::vec3(b) - glm::vec3(a))};
}

// ---------------------------------------------------------------------------
// Geometry

struct Mesh {
    std::vector<asset::Vertex> verts;
    std::vector<std::uint32_t> indices;
};

inline void add_quad(Mesh& m, const std::array<glm::vec3, 4>& corners, glm::vec3 normal) {
    const auto base = static_cast<std::uint32_t>(m.verts.size());
    const glm::vec3 n = glm::normalize(normal);
    const glm::vec3 t0 = std::abs(n.x) > 0.9F ? glm::vec3(0.0F, 0.0F, 1.0F) : glm::vec3(1.0F, 0.0F, 0.0F);
    for (const glm::vec3& c : corners) {
        asset::Vertex v{};
        v.position = c;
        v.normal = n;
        v.tangent = {glm::normalize(t0 - n * glm::dot(t0, n)), 1.0F};
        m.verts.push_back(v);
    }
    for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) m.indices.push_back(base + i);
}

// A flat floor at y = 0 over [-half, half]^2 whose shading normal is
// `normal` (a stand-in for a normal map: the geometry stays flat).
inline Mesh flat_floor(float half, glm::vec3 normal = {0.0F, 1.0F, 0.0F}) {
    Mesh m;
    add_quad(m, {{{-half, 0.0F, half}, {half, 0.0F, half}, {half, 0.0F, -half}, {-half, 0.0F, -half}}},
             normal);
    return m;
}

// The tile's own triangles (two per texel quad): what the rendered terrain
// is, as opposed to the bilinear height the shaders sample.
inline Mesh tile_mesh(const WaterTile& t) {
    Mesh m;
    const std::uint32_t res = t.tile.resolution;
    const float step = t.tile.size_m / static_cast<float>(res - 1);
    for (std::uint32_t z = 0; z < res; ++z) {
        for (std::uint32_t x = 0; x < res; ++x) {
            asset::Vertex v{};
            v.position = {t.tile.origin_xz.x + static_cast<float>(x) * step,
                          t.tile.base_y + t.heights_m[static_cast<std::size_t>(z) * res + x],
                          t.tile.origin_xz.y + static_cast<float>(z) * step};
            v.normal = t.normal({v.position.x, v.position.z});
            v.tangent = {1.0F, 0.0F, 0.0F, 1.0F};
            m.verts.push_back(v);
        }
    }
    for (std::uint32_t z = 0; z + 1 < res; ++z) {
        for (std::uint32_t x = 0; x + 1 < res; ++x) {
            const std::uint32_t i = z * res + x;
            for (const std::uint32_t k : {i, i + res, i + res + 1, i, i + res + 1, i + 1}) {
                m.indices.push_back(k);
            }
        }
    }
    return m;
}

// Nearest hit of `ray` with the mesh's triangles (Moller-Trumbore).
inline std::optional<glm::vec3> trace(const Mesh& m, const Ray& ray) {
    float best = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        const glm::vec3 a = m.verts[m.indices[i]].position;
        const glm::vec3 e1 = m.verts[m.indices[i + 1]].position - a;
        const glm::vec3 e2 = m.verts[m.indices[i + 2]].position - a;
        const glm::vec3 p = glm::cross(ray.dir, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < 1e-9F) continue;
        const glm::vec3 s = ray.origin - a;
        const float u = glm::dot(s, p) / det;
        const glm::vec3 q = glm::cross(s, e1);
        const float v = glm::dot(ray.dir, q) / det;
        const float t = glm::dot(e2, q) / det;
        if (u < 0.0F || v < 0.0F || u + v > 1.0F || t <= 0.0F || t >= best) continue;
        best = t;
    }
    if (best == std::numeric_limits<float>::max()) return std::nullopt;
    return ray.origin + ray.dir * best;
}

// ---------------------------------------------------------------------------
// Rendering

struct Object {
    const Mesh* mesh = nullptr;
    glm::vec3   albedo{0.3F};
    float       roughness = 0.9F;
};

struct Scene {
    View view;
    std::vector<Object> objects;
    r::WeatherSurfaces weather{.wetness = k_soaked};
    std::vector<const WaterTile*> tiles;
    float reach_m = 1.0e5F;
    // Lighting (render_hdr only).
    bool  sky = false;         // a pale HDRI sky: image-based light + reflections
    bool  ssr = false;         // screen-space reflections (needs a few frames)
    std::function<float(std::uint32_t, std::uint32_t)> ao{}; // GTAO stand-in visibility
};

struct Uploaded {
    std::vector<asset::MeshAsset>     meshes;
    std::vector<asset::MaterialAsset> materials;
    std::vector<r::DrawItem>          items;
};

inline std::expected<Uploaded, Error> upload(quat::test::GpuContext& g, const Scene& s) {
    Uploaded u;
    u.meshes.reserve(s.objects.size());
    u.materials.reserve(s.objects.size());
    for (const Object& o : s.objects) {
        auto mesh = quat::test::upload_mesh(g, o.mesh->verts, o.mesh->indices);
        if (!mesh) return std::unexpected(mesh.error());
        asset::PbrMaterialParams p;
        p.base_color_factor = {o.albedo, 1.0F};
        p.metallic_factor = 0.0F;
        p.roughness_factor = o.roughness;
        p.flags |= asset::material_double_sided;
        auto mat = asset::upload_material(p, asset::MaterialTextures{}, g.allocator, g.transfer);
        if (!mat) return std::unexpected(mat.error());
        u.meshes.push_back(std::move(*mesh));
        u.materials.push_back(std::move(*mat));
    }
    for (std::size_t i = 0; i < u.meshes.size(); ++i) {
        u.items.push_back({&u.meshes[i], &u.materials[i], glm::mat4(1.0F)});
    }
    return u;
}

inline r::WeatherGBufferInputs wet_inputs(const Scene& s, std::vector<r::TerrainHeightTile>& tiles) {
    tiles.clear();
    for (const WaterTile* t : s.tiles) tiles.push_back(t->tile);
    r::PuddleTerrainReach reach{.count = std::min(tiles.size(), r::k_weather_terrain_tiles),
                                .reach_m = s.reach_m};
    return {.weather = s.weather,
            .terrain = tiles,
            .terrain_reach = reach,
            .inv_view_proj = glm::inverse(s.view.view_proj),
            .camera_pos = s.view.camera,
            .extent = k_extent};
}

// The standing-water share the pass writes (R8), one value per pixel.
inline std::expected<std::vector<float>, Error> render_mask(quat::test::GpuContext& g, const Scene& s) {
    auto u = upload(g, s);
    if (!u) return std::unexpected(u.error());
    auto mesh_pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh_pass) return std::unexpected(mesh_pass.error());
    auto wet = r::WeatherGBufferPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!wet) return std::unexpected(wet.error());
    rhi::TransientImagePool pool(g.device, g.allocator);
    rhi::RenderGraph graph(pool);
    auto gbuffer = mesh_pass->add_to_graph(graph, k_extent, s.view.view_proj, u->items);
    if (!gbuffer) return std::unexpected(gbuffer.error());
    std::vector<r::TerrainHeightTile> tiles;
    auto water = wet->add_to_graph(graph, *gbuffer, wet_inputs(s, tiles));
    if (!water) return std::unexpected(water.error());
    if (!water->valid()) return std::unexpected(Error{"no standing-water target"});
    auto img = quat::test::render_to_host(g, graph, *water, k_extent, 1);
    if (!img) return std::unexpected(img.error());
    std::vector<float> out;
    for (const std::uint8_t b : img->bytes) out.push_back(static_cast<float>(b) / 255.0F);
    return out;
}

// A pale, slightly blue sky all round (an HDRI, so it lights and reflects).
inline std::expected<r::HdriEnvironment, Error> pale_sky(quat::test::GpuContext& g) {
    asset::HdrImage sky;
    sky.width = 64;
    sky.height = 32;
    sky.pixels = asset::PixelBuffer::allocate(asset::hdr_decoded_bytes(64, 32));
    auto* p = reinterpret_cast<float*>(sky.pixels.data());
    for (std::size_t i = 0; i < 64 * 32; ++i) {
        p[i * 3] = 0.6F;
        p[i * 3 + 1] = 0.7F;
        p[i * 3 + 2] = 0.9F;
    }
    auto env = r::HdriEnvironment::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!env) return std::unexpected(env.error());
    if (auto set = env->set_image(sky, g.transfer); !set) return std::unexpected(set.error());
    rhi::RenderGraph bake;
    if (auto b = env->add_bake_to_graph(bake, {}); !b) return std::unexpected(b.error());
    if (auto c = bake.compile(); !c) return std::unexpected(c.error());
    auto ran = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { bake.execute(cmd); });
    if (!ran) return std::unexpected(ran.error());
    return std::move(*env);
}

// The lit frame (RGBA16F HDR) after `frames` frames (SSR reads the previous one).
inline std::expected<HostImage, Error> render_hdr(quat::test::GpuContext& g, const Scene& s,
                                           int frames = 1) {
    auto u = upload(g, s);
    if (!u) return std::unexpected(u.error());
    auto mesh_pass = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    auto wet = r::WeatherGBufferPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto hiz = r::HiZPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    auto ssr = r::SsrPass::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!mesh_pass || !wet || !lighting || !hiz || !ssr) {
        return std::unexpected(Error{"pass creation failed"});
    }
    std::optional<r::HdriEnvironment> env;
    if (s.sky) {
        auto e = pale_sky(g);
        if (!e) return std::unexpected(e.error());
        env.emplace(std::move(*e));
    }
    // The GTAO stand-in: rgb = bent normal (up), a = visibility.
    std::optional<rhi::GpuImage> ao_image;
    std::optional<rhi::ImageView> ao_view;
    if (s.ao) {
        std::vector<std::uint8_t> texels;
        for (std::uint32_t y = 0; y < k_extent.height; ++y) {
            for (std::uint32_t x = 0; x < k_extent.width; ++x) {
                const float vis = std::clamp(s.ao(x, y), 0.0F, 1.0F);
                texels.insert(texels.end(),
                              {128, 255, 128, static_cast<std::uint8_t>(std::lround(vis * 255.0F))});
            }
        }
        auto img = rhi::upload_device_image(g.allocator, g.transfer, texels.data(), texels.size(),
                                            k_extent, VK_FORMAT_R8G8B8A8_UNORM);
        if (!img) return std::unexpected(img.error());
        ao_image.emplace(std::move(*img));
        auto view = rhi::create_image_view(g.device.handle(), ao_image->handle(),
                                           VK_FORMAT_R8G8B8A8_UNORM);
        if (!view) return std::unexpected(view.error());
        ao_view.emplace(std::move(*view));
    }
    r::DirectionalLightParams light;
    light.direction = glm::vec4(glm::normalize(glm::vec3(0.0F, 1.0F, 1.0F)), 0.0F);
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F};
    r::SsrSettings ssr_settings;
    ssr_settings.enabled = s.ssr;
    ssr_settings.quality = static_cast<int>(r::SsrQuality::high);
    const glm::mat4 vp = s.view.view_proj;
    std::expected<HostImage, Error> image = std::unexpected(Error{"no frames"});
    for (int frame = 0; frame < frames; ++frame) {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = mesh_pass->add_to_graph(graph, k_extent, vp, u->items);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        std::vector<r::TerrainHeightTile> tiles;
        auto water = wet->add_to_graph(graph, *gbuffer, wet_inputs(s, tiles));
        if (!water) return std::unexpected(water.error());
        auto pyramid = hiz->add_to_graph(graph, gbuffer->depth, k_extent);
        if (!pyramid) return std::unexpected(pyramid.error());
        r::SsrInputs in;
        in.depth = gbuffer->depth;
        in.normal = gbuffer->normal;
        in.material = gbuffer->material;
        in.velocity = gbuffer->velocity;
        in.hiz = *pyramid;
        in.view_proj = vp;
        in.camera_pos = s.view.camera;
        in.extent = k_extent;
        in.frame_index = static_cast<std::uint64_t>(frame);
        auto reflections = ssr->add_to_graph(graph, 0, in, ssr_settings);
        if (!reflections) return std::unexpected(reflections.error());
        r::LightingTuning tuning;
        tuning.weather = s.weather;
        tuning.standing_water = *water;
        tuning.reflections = *reflections;
        r::LightingOcclusion occlusion;
        if (ao_image) {
            occlusion.ao = graph.import_image("gtao_standin", ao_image->handle(), ao_view->handle(),
                                              VK_FORMAT_R8G8B8A8_UNORM, k_extent,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        auto hdr = lighting->add_to_graph(graph, *gbuffer, k_extent, light, glm::inverse(vp),
                                          s.view.camera, occlusion, {}, s.sky,
                                          env ? env->views() : r::IblViewSet{}, VK_NULL_HANDLE,
                                          VK_NULL_HANDLE, tuning);
        if (!hdr) return std::unexpected(hdr.error());
        ssr->add_color_copy(graph, *hdr);
        image = quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
        if (!image) return image;
    }
    return image;
}

inline glm::uvec2 pixel_of(const View& v, const glm::vec3& world) {
    const glm::vec4 c = v.view_proj * glm::vec4(world, 1.0F);
    const glm::vec2 uv = glm::vec2(c) / c.w * 0.5F + 0.5F;
    return {static_cast<std::uint32_t>(uv.x * static_cast<float>(k_extent.width)),
            static_cast<std::uint32_t>(uv.y * static_cast<float>(k_extent.height))};
}

inline float luminance(const glm::vec4& c) { return 0.2126F * c.r + 0.7152F * c.g + 0.0722F * c.b; }

// Pixel-by-pixel comparison of a mask with the CPU mirror's `want(x, y)`
// (nullopt: not compared). The shoreline is steep in the attributes: a
// thousandth of concavity moves the water depth enough to shift a shore
// pixel's cover by a tenth, so the GPU's filtering precision and the unorm8
// storage leave the two within a few hundredths on average and further only
// on the shore. A mismatch is a pixel the two put on opposite sides of it.
struct MaskCheck {
    std::uint32_t compared = 0;
    std::uint32_t mismatches = 0;
    double        abs_error = 0.0; // summed |gpu - cpu|
    [[nodiscard]] double mean_error() const { return compared > 0 ? abs_error / compared : 0.0; }
    std::uint32_t water = 0; // pixels the mirror floods (> 0.95)
    std::uint32_t dry = 0;   // pixels the mirror keeps dry (0)
};
inline MaskCheck compare_mask(const std::vector<float>& got,
                       const std::function<std::optional<float>(std::uint32_t, std::uint32_t)>& want,
                       float tolerance = 0.3F) {
    MaskCheck c;
    for (std::uint32_t y = 0; y < k_extent.height; ++y) {
        for (std::uint32_t x = 0; x < k_extent.width; ++x) {
            const std::optional<float> w = want(x, y);
            if (!w) continue;
            ++c.compared;
            c.water += *w > 0.95F ? 1U : 0U;
            c.dry += *w <= 0.0F ? 1U : 0U;
            const float gpu = got[static_cast<std::size_t>(y) * k_extent.width + x];
            c.abs_error += std::abs(gpu - *w);
            if (std::abs(gpu - *w) > tolerance) {
                ++c.mismatches;
                if (std::getenv("WET_DEBUG") != nullptr) {
                    std::printf("mismatch %u,%u gpu %.3f cpu %.3f\n", x, y, gpu, *w);
                }
            }
        }
    }
    return c;
}

// World point on the y = 0 floor under pixel (x, y) of a top_down(half) view.
inline glm::vec2 floor_xz(std::uint32_t x, std::uint32_t y, float half) {
    const glm::vec2 ndc = (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5F) /
                              glm::vec2(k_extent.width, k_extent.height) * 2.0F -
                          1.0F;
    return ndc * half;
}

} // namespace quat::test::wet
