// Foliage wind bending (R14.2) on the GPU, against the CPU reference
// (engine/renderer/foliage_wind.hpp):
//   * FoliageWindPass evaluates the R13.1 field at each bending instance's
//     root, this frame and last, as weather::sample_wind does;
//   * the GBuffer bends vertices exactly as foliage_wind_position() does
//     (the Slang twin), main bend, branches and leaf flutter alike, and its
//     velocity target carries the motion between last frame's bend and this
//     frame's;
//   * the sun's shadow casters bend the same way: the shadow of a bent
//     caster lands where the bent caster projects, not where the still one
//     would.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "engine/asset/material_asset.hpp"
#include "engine/asset/mesh_asset.hpp"
#include "engine/renderer/foliage_wind.hpp"
#include "engine/renderer/foliage_wind_pass.hpp"
#include "engine/renderer/instance_buffer.hpp"
#include "engine/renderer/mesh_pass.hpp"
#include "engine/renderer/velocity.hpp"
#include "engine/renderer/wind_field_pass.hpp"
#include "engine/rhi/gpu_profiler.hpp"
#include "engine/rhi/render_graph.hpp"
#include "engine/weather/weather_state.hpp"
#include "engine/weather/wind_field.hpp"
#include "render/shadow_scene_fixture.hpp"
#include "render/velocity_rig.hpp"
#include "support/expect_ok.hpp"
#include "support/gpu_context.hpp"
#include "support/render_readback.hpp"

namespace {

namespace r = engine::renderer;
namespace rhi = engine::rhi;
namespace asset = engine::asset;
namespace w = engine::weather;
using quat::test::HostImage;

// A steady wind toward +X: no gusts, no swirl, so the field is exactly
// (speed, 0, 0) everywhere and the reference needs no field evaluation.
w::WindFieldParams steady(float speed) {
    w::WindFieldParams p;
    p.direction = {1.0F, 0.0F};
    p.speed = speed;
    return p;
}

r::FoliageWindInput steady_input(float speed, float t, float dt) {
    const w::WindFieldParams p = steady(speed);
    return r::make_foliage_wind_input(p, p, t, t - dt);
}

// An axis-aligned cube of half size `h` centred at the origin.
void add_cube(std::vector<asset::Vertex>& verts, std::vector<std::uint32_t>& indices, float h) {
    const std::array<glm::vec3, 6> normals{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
                                            {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    for (const glm::vec3& n : normals) {
        const glm::vec3 u = std::abs(n.y) > 0.5F ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 v = glm::cross(n, u);
        const auto base = static_cast<std::uint32_t>(verts.size());
        for (const glm::vec2 c : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1),
                                  glm::vec2(-1, 1)}) {
            asset::Vertex vx;
            vx.position = (n + u * c.x + v * c.y) * h;
            vx.normal = n;
            vx.tangent = glm::vec4(u, 1.0F);
            verts.push_back(vx);
        }
        // Counter-clockwise seen from outside (u x v = n).
        for (std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) indices.push_back(base + i);
    }
}

std::vector<glm::vec3> cube_corners(float h) {
    std::vector<glm::vec3> out;
    for (int i = 0; i < 8; ++i) {
        out.emplace_back((i & 1) != 0 ? h : -h, (i & 2) != 0 ? h : -h, (i & 4) != 0 ? h : -h);
    }
    return out;
}

// Pixel-centre coordinates of a world point under an orthographic view.
glm::vec2 pixel_xy(const glm::mat4& vp, const glm::vec3& p, VkExtent2D extent) {
    const glm::vec4 clip = vp * glm::vec4(p, 1.0F);
    const glm::vec2 ndc = glm::vec2(clip) / clip.w;
    return (ndc * 0.5F + 0.5F) * glm::vec2(extent.width, extent.height) - 0.5F;
}

} // namespace

// The per-instance wind is the R13.1 field at each root (gusts and swirl
// included), this frame's and, at last frame's root, last frame's.
TEST(GpuFoliageWind, InstanceWindMatchesTheCpuField) {
    QUAT_REQUIRE_GPU(g);
    auto pass = r::FoliageWindPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);

    w::WeatherState s;
    s.wind_dir_deg = 35.0F;
    s.wind_speed = 14.0F;
    s.gustiness = 0.9F;
    s.turbulence = 0.8F;
    w::WindAdvection clock;
    clock.advance(s, 600.0F);
    const w::WindFieldParams prev = w::wind_field_params(s, clock);
    const double prev_t = clock.time_s;
    clock.advance(s, 0.05F);
    const w::WindFieldParams cur = w::wind_field_params(s, clock);
    const r::FoliageWindInput input = r::make_foliage_wind_input(cur, prev, clock.time_s, prev_t);

    // Two bending draws (one with its root off the origin) around a still one.
    r::FoliageWindSettings settings;
    settings.bend = 0.05F;
    r::InstancedDrawList list;
    const glm::vec3 root_offset(0.0F, -0.5F, 1.5F);
    const std::array<r::FoliageWindDraw, 2> records{
        r::make_foliage_wind_draw(settings, glm::vec3(0.0F), glm::vec3(0, 1, 0), 8.0F, 2.0F),
        r::make_foliage_wind_draw(settings, root_offset, glm::vec3(0, 1, 0), 8.0F, 2.0F)};
    constexpr std::uint32_t k_per_draw = 40;
    for (std::uint32_t d = 0; d < 3; ++d) {
        r::InstancedDraw draw;
        draw.first_instance = d * k_per_draw;
        draw.instance_count = k_per_draw;
        if (d != 1) draw.wind = records[d == 0 ? 0 : 1];
        list.draws.push_back(draw);
        for (std::uint32_t i = 0; i < k_per_draw; ++i) {
            const float a = static_cast<float>(d * k_per_draw + i);
            const glm::vec3 pos(std::fmod(a * 37.3F, 260.0F) - 130.0F, 3.0F,
                                std::fmod(a * 71.9F, 300.0F) - 150.0F);
            const glm::mat4 model = glm::rotate(glm::translate(glm::mat4(1.0F), pos), a,
                                                glm::vec3(0.0F, 1.0F, 0.0F));
            list.instances.push_back(r::make_instance_data(model));
            list.motion.push_back(r::make_instance_motion(
                glm::translate(model, glm::vec3(-0.7F, 0.0F, 0.4F))));
        }
    }
    r::InstanceBuffer instances;
    r::InstanceBuffer motion;
    auto ia = instances.upload(g->device, g->allocator, list.instances);
    ASSERT_OK(ia);
    auto ma = motion.upload(g->device, g->allocator, list.motion);
    ASSERT_OK(ma);

    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    auto binding = pass->add_to_graph(graph, "foliage_wind", list, *ia, *ma, input);
    ASSERT_OK(binding);
    ASSERT_TRUE(binding->active());
    EXPECT_EQ(binding->index(1), r::foliage_wind_none);
    ASSERT_OK(graph.compile());
    const VkDeviceSize bytes = list.instances.size() * sizeof(r::InstanceWind);
    auto host = quat::test::host_readback_buffer(g->allocator, bytes);
    ASSERT_OK(host);
    ASSERT_OK(quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
        graph.execute(cmd);
        VkMemoryBarrier2 b{};
        b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &dep);
        const VkBufferCopy region{0, 0, bytes};
        vkCmdCopyBuffer(cmd, pass->output_buffer().handle(), host->handle(), 1, &region);
        quat::test::transfer_to_host_barrier(cmd);
    }));
    ASSERT_OK(host->invalidate_mapped());
    std::vector<r::InstanceWind> out(list.instances.size());
    std::memcpy(out.data(), host->mapped(), bytes);

    float worst = 0.0F;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::size_t d = i / k_per_draw;
        if (d == 1) continue; // still: never evaluated, never read
        const glm::vec3 root_obj = d == 0 ? glm::vec3(0.0F) : root_offset;
        const glm::vec3 root(list.instances[i].model * glm::vec4(root_obj, 1.0F));
        const glm::vec3 prev_root(list.motion[i].prev_model * glm::vec4(root_obj, 1.0F));
        const w::WindSample a = w::sample_wind(cur, {root.x, root.z});
        const w::WindSample b = w::sample_wind(prev, {prev_root.x, prev_root.z});
        const glm::vec4 want_cur(a.velocity.x, a.velocity.z, a.gust, input.frame.time.x);
        const glm::vec4 want_prev(b.velocity.x, b.velocity.z, b.gust, input.frame.time.y);
        const float tol = 1e-3F * (1.0F + glm::length(a.velocity));
        for (int k = 0; k < 4; ++k) {
            worst = std::max(worst, std::abs(out[i].current[k] - want_cur[k]) / tol);
            worst = std::max(worst, std::abs(out[i].previous[k] - want_prev[k]) / tol);
        }
    }
    EXPECT_LE(worst, 1.0F) << "largest error / tolerance";
}

// The GBuffer draws every vertex where the CPU reference bends it (main
// bend, branches and leaves; the Slang twin), and the velocity target holds
// the motion from last frame's bend: small cubes spread through a crown,
// seen from the side (orthographic, so bent positions map to pixels
// linearly), each with its own colour.
TEST(GpuFoliageWind, GBufferAndVelocityMatchTheCpuBend) {
    QUAT_REQUIRE_GPU(g);
    constexpr VkExtent2D k_extent{256, 256};
    constexpr float k_half = 0.08F;
    constexpr int k_cubes = 12;
    std::vector<asset::Vertex> verts;
    std::vector<std::uint32_t> indices;
    add_cube(verts, indices, k_half);
    auto mesh = quat::test::upload_mesh(*g, verts, indices);
    ASSERT_OK(mesh);

    r::FoliageWindSettings settings;
    settings.bend = 0.06F;
    settings.branch = 0.12F;
    settings.sway = 0.4F;
    settings.frequency_hz = 0.4F;
    settings.flutter = 0.05F;
    settings.flutter_hz = 1.7F;
    // A 4 m plant with a 2 m crown, rooted 1 m left of the view's centre.
    const glm::vec3 root(-1.0F, 0.0F, 0.0F);

    std::vector<asset::MaterialAsset> materials;
    std::vector<r::DrawItem> items;
    std::vector<glm::mat4> models;
    materials.reserve(k_cubes);
    for (int i = 0; i < k_cubes; ++i) {
        asset::PbrMaterialParams params;
        params.base_color_factor = glm::vec4(static_cast<float>(20 + 18 * i) / 255.0F, 0.5F, 0.5F, 1.0F);
        params.roughness_factor = 1.0F;
        params.metallic_factor = 0.0F;
        auto m = asset::upload_material(params, {}, g->allocator, g->transfer);
        ASSERT_OK(m);
        materials.push_back(std::move(*m));
        // Distinct x, y and z for every cube: no overlap in the side view.
        const glm::vec3 at(-2.4F + 0.4F * static_cast<float>(i),
                           0.6F + 0.28F * static_cast<float>((i * 5) % k_cubes),
                           -1.6F + 0.27F * static_cast<float>((i * 7) % k_cubes));
        models.push_back(glm::translate(glm::mat4(1.0F), at));
    }
    // Every cube is a part of the same plant: its record is the plant's seen
    // from the cube's frame.
    const asset::Aabb plant{{-2.0F, 0.0F, -2.0F}, {2.0F, 4.0F, 2.0F}};
    std::vector<r::FoliageWindDraw> records;
    for (int i = 0; i < k_cubes; ++i) {
        const glm::mat4 local = glm::translate(glm::mat4(1.0F), -root) * models[i];
        records.push_back(r::make_foliage_wind_part(settings, plant, local));
        r::DrawItem item;
        item.mesh = &*mesh;
        item.material = &materials[i];
        item.model = models[i];
        item.wind = records.back();
        item.bounds = r::foliage_wind_bounds(mesh->bounds, item.wind);
        items.push_back(item);
    }

    // Side view along -Z, orthographic over x in [-3, 3], y in [-0.5, 5.5]
    // (view space is centred on the eye's height, 2.5 m).
    glm::mat4 proj = glm::ortho(-3.0F, 3.0F, -3.0F, 3.0F, 0.1F, 30.0F);
    proj[1][1] *= -1.0F;
    const glm::mat4 vp =
        proj * glm::lookAt(glm::vec3(0.0F, 2.5F, 12.0F), glm::vec3(0.0F, 2.5F, 0.0F),
                           glm::vec3(0.0F, 1.0F, 0.0F));
    constexpr float k_speed = 12.0F;
    constexpr float k_time = 37.25F;
    constexpr float k_dt = 0.05F;
    const r::FoliageWindInput input = steady_input(k_speed, k_time, k_dt);

    auto mesh_pass = r::MeshPass::create(g->device, g->allocator, g->cache, g->transfer,
                                         g->shader_dir);
    ASSERT_OK(mesh_pass);
    mesh_pass->set_foliage_wind(input);
    const auto render = [&](bool velocity) -> std::expected<HostImage, engine::core::Error> {
        rhi::TransientImagePool pool(g->device, g->allocator);
        rhi::RenderGraph graph(pool);
        auto t = mesh_pass->add_to_graph(graph, k_extent, vp, items);
        if (!t) return std::unexpected(t.error());
        return quat::test::render_to_host(*g, graph, velocity ? t->velocity : t->albedo, k_extent,
                                          4);
    };
    auto albedo = render(false);
    ASSERT_OK(albedo);
    auto velocity = render(true);
    ASSERT_OK(velocity);

    const r::InstanceWindSample cur{k_speed, 0.0F, 1.0F, input.frame.time.x};
    const r::InstanceWindSample prev{k_speed, 0.0F, 1.0F, input.frame.time.y};
    float moved = 0.0F;
    for (int i = 0; i < k_cubes; ++i) {
        // The cube's covered pixels and their centroid.
        const int id = 20 + 18 * i;
        glm::dvec2 sum(0.0);
        int count = 0;
        for (std::uint32_t y = 0; y < k_extent.height; ++y) {
            for (std::uint32_t x = 0; x < k_extent.width; ++x) {
                const glm::ivec4 c = albedo->rgba8(x, y);
                if (c.a > 0 && std::abs(c.r - id) <= 1) {
                    sum += glm::dvec2(x, y);
                    ++count;
                }
            }
        }
        ASSERT_GT(count, 20) << "cube " << i;
        const glm::vec2 centroid = glm::vec2(sum / static_cast<double>(count));
        // The reference: the bent corners' mean, projected.
        glm::vec2 want(0.0F);
        glm::vec2 still(0.0F);
        for (const glm::vec3& c : cube_corners(k_half)) {
            want += pixel_xy(vp, r::foliage_wind_position(records[i], models[i], c, cur), k_extent);
            still += pixel_xy(vp, glm::vec3(models[i] * glm::vec4(c, 1.0F)), k_extent);
        }
        want /= 8.0F;
        still /= 8.0F;
        moved = std::max(moved, glm::length(want - still));
        // The cube itself deforms a little (its corners flutter out of step).
        EXPECT_NEAR(centroid.x, want.x, 1.0F) << "cube " << i;
        EXPECT_NEAR(centroid.y, want.y, 1.0F) << "cube " << i;

        // Velocity at a pixel of the front face: last frame's bend to this
        // one's. The leaf phases vary across the cube, so the reference is
        // what the rasteriser does: the corners' velocities, interpolated
        // barycentrically at the pixel centre in the triangle (of the face's
        // two) that covers it (screen-linear under the orthographic view).
        std::array<glm::vec2, 4> corner_px{};
        std::array<glm::vec2, 4> corner_vel{};
        const std::array<glm::vec2, 4> corners{
            {{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}};
        glm::vec2 face_centre(0.0F);
        for (std::size_t k = 0; k < corners.size(); ++k) {
            // add_cube's +Z face: vertex k at (n + u c.x + v c.y) h with
            // u = +Y, v = -X, so the triangles below are the mesh's own.
            const glm::vec3 c(-corners[k].y * k_half, corners[k].x * k_half, k_half);
            const glm::vec3 a = r::foliage_wind_position(records[i], models[i], c, cur);
            const glm::vec3 b = r::foliage_wind_position(records[i], models[i], c, prev);
            corner_px[k] = pixel_xy(vp, a, k_extent);
            corner_vel[k] = r::surface_velocity(a, b, vp, vp);
            face_centre += 0.25F * corner_px[k];
        }
        // A pixel off the shared diagonal, a quarter of the way to corner 1.
        const glm::vec2 px = glm::round(face_centre + 0.25F * (corner_px[1] - face_centre));
        glm::vec2 ref(0.0F);
        bool inside = false;
        for (const std::array<int, 3> tri : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) {
            const glm::vec2 p0 = corner_px[tri[0]];
            const glm::vec2 e1 = corner_px[tri[1]] - p0;
            const glm::vec2 e2 = corner_px[tri[2]] - p0;
            const glm::vec2 q = px - p0;
            const float det = e1.x * e2.y - e1.y * e2.x;
            const float u = (q.x * e2.y - q.y * e2.x) / det;
            const float v = (e1.x * q.y - e1.y * q.x) / det;
            if (u < -1e-4F || v < -1e-4F || u + v > 1.0F + 1e-4F) continue;
            ref = corner_vel[tri[0]] * (1.0F - u - v) + corner_vel[tri[1]] * u +
                  corner_vel[tri[2]] * v;
            inside = true;
            break;
        }
        ASSERT_TRUE(inside) << "cube " << i;
        const glm::vec2 got = quat::test::velocity::velocity_at(
            *velocity, static_cast<std::uint32_t>(px.x), static_cast<std::uint32_t>(px.y));
        EXPECT_NEAR(got.x, ref.x, std::abs(ref.x) * 0.1F + 2e-4F) << "cube " << i;
        EXPECT_NEAR(got.y, ref.y, std::abs(ref.y) * 0.1F + 2e-4F) << "cube " << i;
    }
    // The wind moved the crown by several pixels: the check is not vacuous.
    EXPECT_GT(moved, 4.0F);
}

// The sun's shadow follows the bend: a caster quad on top of a 3 m plant,
// bent downwind, shadows the floor where the bent quad projects along the
// sun (and not where the still quad would).
TEST(GpuFoliageWind, ShadowCastersBendWithTheGBuffer) {
    QUAT_REQUIRE_GPU(g);
    namespace ss = quat::test::shadow_scene;
    auto passes = ss::make_passes(*g);
    ASSERT_OK(passes);
    auto floor = ss::upload_quad(*g, 0.0F, 8.0F);
    ASSERT_OK(floor);
    constexpr float k_height = 3.0F;
    constexpr float k_half = 0.5F;
    auto caster = ss::upload_quad(*g, k_height, k_half);
    ASSERT_OK(caster);
    asset::PbrMaterialParams grey;
    grey.base_color_factor = glm::vec4(0.6F, 0.6F, 0.6F, 1.0F);
    grey.metallic_factor = 0.0F;
    grey.roughness_factor = 1.0F;
    auto material = ss::upload_params(*g, grey);
    ASSERT_OK(material);

    r::FoliageWindSettings settings;
    settings.bend = 0.3F; // a strongly bending plant: the tip moves ~0.5 m
    const r::FoliageWindDraw record = r::make_foliage_wind_draw(
        settings, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F), k_height, 1.0F);
    const r::FoliageWindInput input = steady_input(15.0F, 5.0F, 0.0F);
    const r::InstanceWindSample wind{15.0F, 0.0F, 1.0F, input.frame.time.x};

    r::DrawItem floor_item{&*floor, &*material, glm::mat4(1.0F)};
    r::DrawItem caster_item{&*caster, &*material, glm::mat4(1.0F)};
    caster_item.wind = record;
    caster_item.bounds = r::foliage_wind_bounds(caster->bounds, record);
    const std::array<r::DrawItem, 2> draws{floor_item, caster_item};
    const auto cam = ss::shadow_camera();

    // The shadow's extent along the floor's z = 0 line (the part of it the
    // camera sees, -4.2 .. 0.5 m; the shadow lies around -3 m).
    const auto shadow_span = [&](const HostImage& img) {
        const float lit = ss::luma(ss::mean_rgb(img, cam, {-4.0F, 0.0F, 0.0F}));
        float lo = std::numeric_limits<float>::max();
        float hi = std::numeric_limits<float>::lowest();
        for (float x = -4.2F; x <= 0.5F; x += 0.01F) {
            if (ss::luma(ss::mean_rgb(img, cam, {x, 0.0F, 0.0F})) < 0.5F * lit) {
                lo = std::min(lo, x);
                hi = std::max(hi, x);
            }
        }
        return glm::vec2(lo, hi);
    };
    passes->mesh.set_foliage_wind(input);
    passes->shadow.set_foliage_wind(input);
    auto bent = ss::render_lit(*g, *passes, cam, draws, draws);
    ASSERT_OK(bent);
    passes->mesh.set_foliage_wind(r::FoliageWindInput{});
    passes->shadow.set_foliage_wind(r::FoliageWindInput{});
    auto calm = ss::render_lit(*g, *passes, cam, draws, draws);
    ASSERT_OK(calm);

    // Where the caster's z = 0 edge points land on the floor along the sun
    // (k_to_light = (1, 1, 0) / sqrt 2: a point at height y shadows x - y).
    const auto expected_span = [&](bool with_wind) {
        glm::vec2 span(std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest());
        for (float x = -k_half; x <= k_half + 1e-4F; x += 0.05F) {
            const glm::vec3 p(x, k_height, 0.0F);
            const glm::vec3 q =
                with_wind ? r::foliage_wind_position(record, glm::mat4(1.0F), p, wind) : p;
            span.x = std::min(span.x, q.x - q.y);
            span.y = std::max(span.y, q.x - q.y);
        }
        return span;
    };
    const glm::vec2 got_bent = shadow_span(*bent);
    const glm::vec2 got_calm = shadow_span(*calm);
    const glm::vec2 want_bent = expected_span(true);
    const glm::vec2 want_calm = expected_span(false);
    ASSERT_GT(want_bent.x - want_calm.x, 0.3F); // the bend moves the shadow visibly
    EXPECT_NEAR(got_calm.x, want_calm.x, 0.1F);
    EXPECT_NEAR(got_calm.y, want_calm.y, 0.1F);
    EXPECT_NEAR(got_bent.x, want_bent.x, 0.1F);
    EXPECT_NEAR(got_bent.y, want_bent.y, 0.1F);
}

// Regression (found by --validation): a set-less compute pipeline (buffer
// device addresses only) dispatched after a pass that left a descriptor
// buffer bound at the compute bind point must have been created with
// VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT, or the dispatch is
// VUID-vkCmdDispatch-None-08117. The wind field (descriptor buffer) and the
// foliage wind (set-less) record into one command buffer here; under
// --validation the layer's error fails the test.
TEST(GpuFoliageWind, SetLessDispatchAfterADescriptorBufferPass) {
    QUAT_REQUIRE_GPU(g);
    auto field = r::WindFieldPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(field);
    auto pass = r::FoliageWindPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    r::InstancedDrawList list;
    r::FoliageWindSettings settings;
    settings.bend = 0.05F;
    r::InstancedDraw draw;
    draw.instance_count = 1;
    draw.wind = r::make_foliage_wind_draw(settings, glm::vec3(0.0F), glm::vec3(0, 1, 0), 5.0F, 1.0F);
    list.draws.push_back(draw);
    list.instances.push_back(r::make_instance_data(glm::mat4(1.0F)));
    r::InstanceBuffer instances;
    auto ia = instances.upload(g->device, g->allocator, list.instances);
    ASSERT_OK(ia);

    const w::WindFieldParams p = steady(8.0F);
    rhi::TransientImagePool pool(g->device, g->allocator);
    rhi::RenderGraph graph(pool);
    auto out = field->add_to_graph(graph, p, glm::vec2(0.0F));
    ASSERT_OK(out);
    auto binding = pass->add_to_graph(graph, "foliage_wind", list, *ia, 0,
                                      r::make_foliage_wind_input(p, p, 1.0, 1.0));
    ASSERT_OK(binding);
    ASSERT_TRUE(binding->active());
    constexpr VkExtent2D extent{r::wind_field_resolution, r::wind_field_resolution};
    // Reading the texture back runs the whole graph (both dispatches).
    ASSERT_OK(quat::test::render_to_host(*g, graph, out->texture, extent, 8));
}

// The wind pass's GPU cost at 1k / 10k / 50k bending instances (timestamp
// queries around the dispatch), logged for the PR and profiling runs, not
// asserted: the numbers belong to the device the suite runs on.
TEST(GpuFoliageWind, LogsTheDispatchCost) {
    QUAT_REQUIRE_GPU(g);
    auto profiler = rhi::GpuProfiler::create(g->device);
    ASSERT_OK(profiler);
    if (!profiler->supported()) GTEST_SKIP() << "no timestamps: " << profiler->status();
    auto pass = r::FoliageWindPass::create(g->device, g->allocator, g->cache, g->shader_dir);
    ASSERT_OK(pass);
    w::WeatherState s;
    s.wind_speed = 12.0F;
    s.gustiness = 0.8F;
    s.turbulence = 0.7F;
    w::WindAdvection clock;
    clock.advance(s, 100.0F);
    const w::WindFieldParams p = w::wind_field_params(s, clock);
    const r::FoliageWindInput input =
        r::make_foliage_wind_input(p, p, clock.time_s, clock.time_s - 1.0 / 60.0);
    r::FoliageWindSettings settings;
    settings.bend = 0.05F;
    std::uint64_t frame = 0;
    for (const std::uint32_t n : {1000U, 10000U, 50000U}) {
        r::InstancedDrawList list;
        r::InstancedDraw draw;
        draw.instance_count = n;
        draw.wind =
            r::make_foliage_wind_draw(settings, glm::vec3(0.0F), glm::vec3(0, 1, 0), 10.0F, 3.0F);
        list.draws.push_back(draw);
        for (std::uint32_t i = 0; i < n; ++i) {
            list.instances.push_back(r::make_instance_data(glm::translate(
                glm::mat4(1.0F), glm::vec3(static_cast<float>(i % 300), 0.0F,
                                           static_cast<float>(i / 300)))));
        }
        r::InstanceBuffer instances;
        auto ia = instances.upload(g->device, g->allocator, list.instances);
        ASSERT_OK(ia);
        float best = std::numeric_limits<float>::max();
        for (int rep = 0; rep < 5; ++rep) {
            rhi::TransientImagePool pool(g->device, g->allocator);
            rhi::RenderGraph graph(pool);
            auto binding = pass->add_to_graph(graph, "foliage_wind", list, *ia, 0, input);
            ASSERT_OK(binding);
            ASSERT_OK(graph.compile());
            ASSERT_OK(quat::test::submit_and_wait(g->device, [&](VkCommandBuffer cmd) {
                profiler->begin_frame(cmd, 0, frame);
                graph.execute(cmd, &*profiler);
                profiler->end_frame(cmd);
            }));
            const auto result = profiler->collect(0);
            ASSERT_TRUE(result.has_value());
            best = std::min(best, result->total_ms);
            ++frame;
        }
        std::printf("[foliage wind] %u bending instances: %.4f ms GPU (best of 5)\n", n,
                    static_cast<double>(best));
    }
}
