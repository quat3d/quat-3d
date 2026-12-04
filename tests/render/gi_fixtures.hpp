#pragma once

// Shared fixtures of the R15.1 radiance-cache GPU tests
// (gi_probe_volume_test.cpp, gi_voxel_scene_test.cpp): box scenes, the
// passes (GBuffer, lighting, probe volume, voxel tracer) and a renderer that
// runs the cache for a number of frames and reads back the lit HDR.

#include <algorithm>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace quat::test::gi {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
using engine::core::Error;

inline constexpr VkExtent2D k_extent{128, 128};

struct Box {
    glm::vec3 lo;
    glm::vec3 hi;
    int       material = 0;
};

struct Scene {
    std::vector<asset::MeshAsset>     meshes;
    std::vector<asset::MaterialAsset> materials;
    std::vector<glm::mat4>            models;
    std::vector<int>                  material_of;
    occ::Camera                       cam;

    [[nodiscard]] std::vector<r::DrawItem> draws() const {
        std::vector<r::DrawItem> out;
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            out.push_back({&meshes[i], &materials[static_cast<std::size_t>(material_of[i])],
                           models[i]});
        }
        return out;
    }
};

inline std::expected<asset::MaterialAsset, Error> upload_color(quat::test::GpuContext& g,
                                                        const glm::vec3& albedo) {
    asset::PbrMaterialParams params;
    params.base_color_factor = {albedo, 1.0F};
    params.metallic_factor = 0.0F;
    params.roughness_factor = 1.0F;
    return asset::upload_material(params, asset::MaterialTextures{}, g.allocator, g.transfer);
}

inline std::expected<Scene, Error> make_scene(quat::test::GpuContext& g, const std::vector<Box>& boxes,
                                       const std::vector<glm::vec3>& colors,
                                       const occ::Camera& cam) {
    Scene s;
    for (const glm::vec3& c : colors) {
        auto m = upload_color(g, c);
        if (!m) return std::unexpected(m.error());
        s.materials.push_back(std::move(*m));
    }
    for (const Box& b : boxes) {
        auto mesh = occ::upload_box(g, b.lo, b.hi);
        if (!mesh) return std::unexpected(mesh.error());
        s.meshes.push_back(std::move(*mesh));
        s.models.emplace_back(1.0F);
        s.material_of.push_back(b.material);
    }
    s.cam = cam;
    return s;
}

inline r::GiSettings test_gi() {
    r::GiSettings s;
    s.enabled = true;
    // 16.5 x 7.5 m around the camera: the tests place their cameras so the
    // floor points they read lie inside it, away from its fade band.
    s.probes_xz = 12;
    s.probes_y = 6;
    s.probe_spacing_m = 1.5F;
    s.rays_per_probe = 64;
    s.hysteresis = 0.5F; // converges in a few frames
    return s;
}

struct Passes {
    r::MeshPass                      mesh;
    r::LightingPass                  lighting;
    r::ProbeVolume                   probes;
    std::unique_ptr<r::VoxelTracer>  tracer;
};

inline std::expected<Passes, Error> make_passes(quat::test::GpuContext& g) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());
    auto probes = r::ProbeVolume::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!probes) return std::unexpected(probes.error());
    auto tracer = r::VoxelTracer::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!tracer) return std::unexpected(tracer.error());
    return Passes{std::move(*mesh), std::move(*lighting), std::move(*probes), std::move(*tracer)};
}

// The lit HDR of the last of `frames` frames (and of the one before it), GI
// on with `gi`, or one frame with GI off. `voxel_draws` replaces the
// scene's draws in the voxel scene (geometry only the tracer sees).
// `lit_boxes`: world boxes of surfaces the cache lights that the voxel
// scene does not hold (probes beside them stay on, GiLitBox).
struct Frames {
    quat::test::HostImage last;
    quat::test::HostImage previous;
};

inline std::expected<Frames, Error> render(quat::test::GpuContext& g, Passes& p, const Scene& scene,
                                    const r::DirectionalLightParams& light,
                                    const r::GiSettings& gi, int frames,
                                    std::span<const r::TerrainHeightTile> terrain = {},
                                    const r::InstancedDrawList* voxel_draws = nullptr,
                                    std::span<const r::GiLitBox> lit_boxes = {}) {
    const std::vector<r::DrawItem> items = scene.draws();
    const r::InstancedDrawList batched = r::batch_draws(items);
    r::GiLighting gl;
    gl.sun_to = glm::normalize(glm::vec3(light.direction));
    gl.sun_radiance = glm::vec3(light.color) * light.color.w;
    gl.ambient = glm::vec3(light.ambient);
    gl.sky_mode = 0;
    Frames out;
    const int count = gi.enabled ? frames : 1;
    for (int f = 0; f < count; ++f) {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = p.mesh.add_to_graph(graph, k_extent, scene.cam.view_proj, items);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        r::LightingTuning tuning;
        if (gi.enabled) {
            const r::ProbeCascade& grid = p.probes.place(gi, scene.cam.position);
            r::VoxelSceneInputs in;
            in.draws = voxel_draws != nullptr ? voxel_draws : &batched;
            in.terrain = terrain;
            if (auto v = p.tracer->prepare(graph, 0, grid, in); !v) {
                return std::unexpected(v.error());
            }
            auto view = p.probes.update(graph, 0, gi, *p.tracer, gl, static_cast<std::uint32_t>(f),
                                        false, lit_boxes);
            if (!view) return std::unexpected(view.error());
            tuning.gi = *view;
        }
        auto hdr = p.lighting.add_to_graph(graph, *gbuffer, k_extent, light,
                                           glm::inverse(scene.cam.view_proj), scene.cam.position,
                                           {}, {}, false, {}, VK_NULL_HANDLE, VK_NULL_HANDLE,
                                           tuning);
        if (!hdr) return std::unexpected(hdr.error());
        if (f + 2 >= count) {
            auto img = quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
            if (!img) return std::unexpected(img.error());
            (f + 1 == count ? out.last : out.previous) = std::move(*img);
            continue;
        }
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g.device,
                                                [&](VkCommandBuffer cmd) { graph.execute(cmd); });
        if (!done) return std::unexpected(done.error());
    }
    return out;
}

inline glm::vec3 at(const quat::test::HostImage& img, const occ::Camera& cam, const glm::vec3& p) {
    const glm::uvec2 px = occ::project(cam.view_proj, p, k_extent);
    return glm::vec3(img.rgba16f(px.x, px.y));
}

inline float luminance(const glm::vec3& c) { return glm::dot(c, glm::vec3(0.2126F, 0.7152F, 0.0722F)); }

// An open-topped room: white floor and back wall, red wall at -x, green
// wall at +x; the sun from high above (tilted along z, so it lights neither
// side wall). With no sky light, all indirect light on the floor comes off
// the walls.
inline std::expected<Scene, Error> make_room(quat::test::GpuContext& g, const occ::Camera& cam) {
    return make_scene(g,
                      {{{-6.0F, -0.5F, -6.0F}, {6.0F, 0.0F, 6.0F}, 0},
                       {{-6.0F, 0.0F, -6.0F}, {-5.6F, 4.0F, 6.0F}, 1},
                       {{5.6F, 0.0F, -6.0F}, {6.0F, 4.0F, 6.0F}, 2},
                       {{-6.0F, 0.0F, -6.0F}, {6.0F, 4.0F, -5.6F}, 0}},
                      {glm::vec3(0.8F), glm::vec3(0.8F, 0.1F, 0.1F), glm::vec3(0.1F, 0.8F, 0.1F)},
                      cam);
}

inline r::DirectionalLightParams room_sun() {
    r::DirectionalLightParams light;
    light.direction = {0.0F, 1.0F, 0.45F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 3.0F};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F};
    return light;
}

inline occ::Camera room_camera() {
    return occ::look_at({0.0F, 3.0F, 6.5F}, {0.0F, 0.5F, 0.0F}, 90.0F);
}

// A closed 8 x 3 x 8 m box (0.4 m walls) on a wide sunlit floor, or the
// same box with a 2 x 1.6 m window in its -x wall (facing away from the
// sun: the sky shines in, the sun does not).
inline std::vector<Box> box_room(bool window) {
    std::vector<Box> boxes{
        {{-40.0F, -0.5F, -40.0F}, {40.0F, 0.0F, 40.0F}, 0},
        {{3.6F, 0.0F, -4.0F}, {4.0F, 3.0F, 4.0F}, 0},
        {{-4.0F, 0.0F, -4.0F}, {4.0F, 3.0F, -3.6F}, 0},
        {{-4.0F, 0.0F, 3.6F}, {4.0F, 3.0F, 4.0F}, 0},
        {{-4.0F, 3.0F, -4.0F}, {4.0F, 3.4F, 4.0F}, 0},
    };
    if (!window) {
        boxes.push_back({{-4.0F, 0.0F, -4.0F}, {-3.6F, 3.0F, 4.0F}, 0});
        return boxes;
    }
    boxes.push_back({{-4.0F, 0.0F, -4.0F}, {-3.6F, 3.0F, -1.0F}, 0});
    boxes.push_back({{-4.0F, 0.0F, 1.0F}, {-3.6F, 3.0F, 4.0F}, 0});
    boxes.push_back({{-4.0F, 0.0F, -1.0F}, {-3.6F, 0.8F, 1.0F}, 0});
    boxes.push_back({{-4.0F, 2.4F, -1.0F}, {-3.6F, 3.0F, 1.0F}, 0});
    return boxes;
}

} // namespace quat::test::gi
