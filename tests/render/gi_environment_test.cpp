// R15.1: the radiance cache under an image-based sky (an HdriEnvironment
// baked from a synthetic panorama: blue sky above, dark ground below). The
// cache replaces the IBL's diffuse irradiance and normalises its specular;
// gi_probe_volume_test.cpp covers the cache itself under a flat ambient.
//
//   * Energy: a floor under the open sky sees only sky, so with GI on its
//     indirect light equals the IBL's (no double counting of the sky, and the
//     tracer's misses are scaled like the IBL).
//   * Environment-map normalisation (Lazarov 2013): inside a closed room the
//     sky's reflection is scaled by the cache's irradiance over the IBL's, so
//     it fades with the diffuse light instead of outshining it; on open
//     ground it is unchanged. Without it the reflection of an unoccluded sky
//     dominated gi-room once exposure adapted to the darker room.

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <vulkan/vulkan.h>

#include "engine/asset/hdr_decode.hpp"
#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/draw_batching.hpp"
#include "engine/renderer/hdri_environment.hpp"
#include "engine/renderer/lighting_pass.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/probe_volume.hpp"
#include "engine/renderer/voxel_tracer.hpp"
#include "engine/rhi/render_graph.hpp"
#include "render/occlusion_fixtures.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/gpu_submit.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace occ = quat::test::occlusion;
using engine::core::Error;

constexpr VkExtent2D k_extent{96, 96};

float luminance(const glm::vec3& c) { return glm::dot(c, glm::vec3(0.2126F, 0.7152F, 0.0722F)); }

// A sky panorama: a blue gradient above the horizon, a dark ground below.
std::expected<r::HdriEnvironment, Error> bake_sky(quat::test::GpuContext& g) {
    constexpr std::uint32_t w = 64;
    constexpr std::uint32_t h = 32;
    asset::HdrImage pano;
    pano.width = w;
    pano.height = h;
    pano.pixels = asset::PixelBuffer::allocate(asset::hdr_decoded_bytes(w, h));
    auto* px = reinterpret_cast<float*>(pano.pixels.data());
    for (std::uint32_t y = 0; y < h; ++y) {
        const float up = 1.0F - static_cast<float>(y) / static_cast<float>(h / 2);
        const glm::vec3 c = y < h / 2 ? glm::mix(glm::vec3(0.6F, 0.75F, 1.0F),
                                                 glm::vec3(0.25F, 0.45F, 1.0F), up)
                                      : glm::vec3(0.12F, 0.11F, 0.1F);
        for (std::uint32_t x = 0; x < w; ++x) {
            for (std::uint32_t i = 0; i < 3; ++i) px[(y * w + x) * 3 + i] = c[static_cast<int>(i)];
        }
    }
    auto env = r::HdriEnvironment::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!env) return std::unexpected(env.error());
    if (auto s = env->set_image(pano, g.transfer); !s) return std::unexpected(s.error());
    rhi::RenderGraph bake;
    if (auto b = env->add_bake_to_graph(bake, {}); !b) return std::unexpected(b.error());
    if (auto c = bake.compile(); !c) return std::unexpected(c.error());
    auto ran = quat::test::submit_and_wait(g.device, [&](VkCommandBuffer cmd) { bake.execute(cmd); });
    if (!ran) return std::unexpected(ran.error());
    return std::move(*env);
}

struct Box {
    glm::vec3 lo;
    glm::vec3 hi;
};

struct Scene {
    std::vector<asset::MeshAsset> meshes;
    asset::MaterialAsset          material;
    occ::Camera                   cam;

    [[nodiscard]] std::vector<r::DrawItem> draws() const {
        std::vector<r::DrawItem> out;
        for (const asset::MeshAsset& m : meshes) out.push_back({&m, &material, glm::mat4(1.0F)});
        return out;
    }
};

// Every box shares one dielectric material of `albedo` and `roughness`.
std::expected<Scene, Error> make_scene(quat::test::GpuContext& g, const std::vector<Box>& boxes,
                                       float albedo, float roughness, const occ::Camera& cam) {
    Scene s;
    asset::PbrMaterialParams params;
    params.base_color_factor = {glm::vec3(albedo), 1.0F};
    params.metallic_factor = 0.0F;
    params.roughness_factor = roughness;
    auto material = asset::upload_material(params, asset::MaterialTextures{}, g.allocator,
                                           g.transfer);
    if (!material) return std::unexpected(material.error());
    s.material = std::move(*material);
    for (const Box& b : boxes) {
        auto mesh = occ::upload_box(g, b.lo, b.hi);
        if (!mesh) return std::unexpected(mesh.error());
        s.meshes.push_back(std::move(*mesh));
    }
    s.cam = cam;
    return s;
}

r::GiSettings test_gi(bool enabled) {
    r::GiSettings s;
    s.enabled = enabled;
    s.probes_xz = 12;
    s.probes_y = 6;
    s.probe_spacing_m = 1.5F;
    s.rays_per_probe = 64;
    s.hysteresis = 0.5F; // converges in a few frames
    return s;
}

// The lit HDR (no sun: image-based light only; the sky enabled, which the
// IBL path needs) after `frames` frames with
// GI on, or one frame with GI off.
std::expected<quat::test::HostImage, Error> render(quat::test::GpuContext& g,
                                                   r::HdriEnvironment& env, const Scene& scene,
                                                   const r::GiSettings& gi, int frames) {
    auto mesh = r::MeshPass::create(g.device, g.allocator, g.cache, g.transfer, g.shader_dir);
    if (!mesh) return std::unexpected(mesh.error());
    auto lighting = r::LightingPass::create(g.device, g.allocator, g.cache, g.shader_dir);
    if (!lighting) return std::unexpected(lighting.error());
    auto probes = r::ProbeVolume::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!probes) return std::unexpected(probes.error());
    auto tracer = r::VoxelTracer::create(g.device, g.allocator, g.cache, g.shader_dir, 1);
    if (!tracer) return std::unexpected(tracer.error());

    const std::vector<r::DrawItem> items = scene.draws();
    const r::InstancedDrawList batched = r::batch_draws(items);
    r::DirectionalLightParams light;
    light.direction = {0.3F, 1.0F, 0.2F, 0.0F};
    light.color = {1.0F, 1.0F, 1.0F, 0.0F};
    light.ambient = {0.0F, 0.0F, 0.0F, 0.0F};
    r::GiLighting gl;
    gl.sun_to = glm::normalize(glm::vec3(light.direction));
    gl.ibl = env.views();
    gl.sky_mode = 3;
    const int count = gi.enabled ? frames : 1;
    for (int f = 0; f < count; ++f) {
        rhi::TransientImagePool pool(g.device, g.allocator);
        rhi::RenderGraph graph(pool);
        auto gbuffer = mesh->add_to_graph(graph, k_extent, scene.cam.view_proj, items);
        if (!gbuffer) return std::unexpected(gbuffer.error());
        r::LightingTuning tuning;
        tuning.environment = env.environment_view();
        if (gi.enabled) {
            const r::ProbeCascade& grid = probes->place(gi, scene.cam.position);
            r::VoxelSceneInputs in;
            in.draws = &batched;
            if (auto v = (*tracer)->prepare(graph, 0, grid, in); !v) {
                return std::unexpected(v.error());
            }
            auto view = probes->update(graph, 0, gi, **tracer, gl, static_cast<std::uint32_t>(f));
            if (!view) return std::unexpected(view.error());
            tuning.gi = *view;
        }
        auto hdr = lighting->add_to_graph(graph, *gbuffer, k_extent, light,
                                          glm::inverse(scene.cam.view_proj), scene.cam.position,
                                          {}, {}, /*enable_sky=*/true, env.views(), VK_NULL_HANDLE,
                                          VK_NULL_HANDLE, tuning);
        if (!hdr) return std::unexpected(hdr.error());
        if (f + 1 == count) return quat::test::render_to_host(g, graph, *hdr, k_extent, 8);
        if (auto c = graph.compile(); !c) return std::unexpected(c.error());
        auto done = quat::test::submit_and_wait(g.device,
                                                [&](VkCommandBuffer cmd) { graph.execute(cmd); });
        if (!done) return std::unexpected(done.error());
    }
    return std::unexpected(Error{"no frame rendered"});
}

glm::vec3 at(const quat::test::HostImage& img, const occ::Camera& cam, const glm::vec3& p) {
    const glm::uvec2 px = occ::project(cam.view_proj, p, k_extent);
    return glm::vec3(img.rgba16f(px.x, px.y));
}

TEST(GpuGiEnvironment, OpenSkyDiffuseMatchesTheIbl) {
    QUAT_REQUIRE_GPU(g);
    auto env = bake_sky(*g);
    ASSERT_OK(env);
    const occ::Camera cam = occ::look_at({0.0F, 2.0F, 3.0F}, {0.0F, 0.0F, 0.0F});
    // A rough grey floor: its pixel is almost all diffuse.
    auto scene = make_scene(*g, {{{-40.0F, -0.5F, -40.0F}, {40.0F, 0.0F, 40.0F}}}, 0.7F, 1.0F, cam);
    ASSERT_OK(scene);
    auto on = render(*g, *env, *scene, test_gi(true), 16);
    ASSERT_OK(on);
    auto off = render(*g, *env, *scene, test_gi(false), 1);
    ASSERT_OK(off);
    const glm::vec3 p(0.0F, 0.0F, 0.0F);
    const glm::vec3 lit_on = at(*on, cam, p);
    const glm::vec3 lit_off = at(*off, cam, p);
    ASSERT_GT(luminance(lit_off), 0.0F);
    const float ratio = luminance(lit_on) / luminance(lit_off);
    RecordProperty("on_over_off", std::to_string(ratio));
    // Only sky above, nothing to bounce from: the cache's light is the
    // IBL's, neither added to it nor scaled differently.
    EXPECT_NEAR(ratio, 1.0F, 0.06F);
    // The same colour (the sky's blue, not a grey stand-in).
    EXPECT_NEAR(lit_on.b / lit_on.r, lit_off.b / lit_off.r, 0.1F * (lit_off.b / lit_off.r));
    // ...and it is the cache's light, not the IBL fallback's (which the two
    // checks above cannot tell apart): half the cache's intensity halves the
    // floor's light (rough, so almost all diffuse).
    r::GiSettings half = test_gi(true);
    half.intensity = 0.5F;
    auto dim = render(*g, *env, *scene, half, 16);
    ASSERT_OK(dim);
    EXPECT_NEAR(luminance(at(*dim, cam, p)) / luminance(lit_on), 0.5F, 0.05F);
}

TEST(GpuGiEnvironment, ClosedRoomDimsTheSkysReflection) {
    QUAT_REQUIRE_GPU(g);
    auto env = bake_sky(*g);
    ASSERT_OK(env);
    // A closed 8 x 3 x 8 m box (0.4 m walls) on a wide floor, all black
    // and glossy: every pixel is the environment's reflection.
    const std::vector<Box> room{
        {{-40.0F, -0.5F, -40.0F}, {40.0F, 0.0F, 40.0F}},
        {{-4.0F, 0.0F, -4.0F}, {-3.6F, 3.0F, 4.0F}},
        {{3.6F, 0.0F, -4.0F}, {4.0F, 3.0F, 4.0F}},
        {{-4.0F, 0.0F, -4.0F}, {4.0F, 3.0F, -3.6F}},
        {{-4.0F, 0.0F, 3.6F}, {4.0F, 3.0F, 4.0F}},
        {{-4.0F, 3.0F, -4.0F}, {4.0F, 3.4F, 4.0F}},
    };
    const occ::Camera inside = occ::look_at({0.0F, 2.0F, 2.5F}, {0.0F, 0.0F, -1.0F});
    // Outside the room, near it and far from it. At 6 m (z = 10) its walls
    // hide 4.2 % of the floor's cosine-weighted sky (Monte Carlo against the
    // box), a real occlusion the cache sees and the IBL does not; at 26 m
    // (z = 30) 0.08 %. The far point checks that the open floor reflects all
    // of the sky, the near one that the room's occlusion does not leak onto
    // the open floor beside it beyond what it really hides (#389: measured
    // at z = 10 against 1.0, lavapipe read 0.948 and the NVIDIA L4 0.938).
    const occ::Camera near_room = occ::look_at({0.0F, 2.0F, 14.0F}, {0.0F, 0.0F, 10.0F});
    const occ::Camera far_room = occ::look_at({0.0F, 2.0F, 34.0F}, {0.0F, 0.0F, 30.0F});
    const std::array<const occ::Camera*, 3> cams{&inside, &near_room, &far_room};
    const std::array<glm::vec3, 3> points{glm::vec3(0.0F, 0.0F, -1.0F),
                                          glm::vec3(0.0F, 0.0F, 10.0F),
                                          glm::vec3(0.0F, 0.0F, 30.0F)};
    std::array<float, 3> ratio{}; // GI on / GI off: inside, near, far
    for (std::size_t i = 0; i < cams.size(); ++i) {
        const occ::Camera& cam = *cams[i];
        const glm::vec3 p = points[i];
        auto scene = make_scene(*g, room, 0.0F, 0.35F, cam);
        ASSERT_OK(scene);
        auto on = render(*g, *env, *scene, test_gi(true), 16);
        ASSERT_OK(on);
        auto off = render(*g, *env, *scene, test_gi(false), 1);
        ASSERT_OK(off);
        const float lit_off = luminance(at(*off, cam, p));
        ASSERT_GT(lit_off, 0.0F);
        ratio[i] = luminance(at(*on, cam, p)) / lit_off;
    }
    RecordProperty("inside", std::to_string(ratio[0]));
    RecordProperty("near", std::to_string(ratio[1]));
    RecordProperty("outside", std::to_string(ratio[2]));
    // The closed room sees no sky: its reflection of the sky is gone...
    EXPECT_LT(ratio[0], 0.05F);
    // ...the floor beside it loses what the room hides, and no more...
    EXPECT_NEAR(ratio[1], 1.0F - 0.042F, 0.06F);
    // ...and the open floor far from it reflects all of it.
    EXPECT_NEAR(ratio[2], 1.0F, 0.06F);
}

} // namespace
