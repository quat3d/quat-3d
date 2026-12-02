// gi-room (assets/scenes/gi_room.json) under the radiance cache, against a
// CPU path-traced ground truth of the same boxes and light
// (support/box_path_tracer.hpp, #413). The cache's indirect light is read
// off the lit HDR as (GI on - GI at intensity 0) / albedo: the direct light
// cancels, and with the flat ambient the lighting pass multiplies the
// cache's E / pi by the albedo alone.

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include "render/gi_fixtures.hpp"
#include "support/box_path_tracer.hpp"
#include "support/expect_ok.hpp"
#include "support/volume_readback.hpp"

namespace {

using namespace quat::test::gi;

float srgb_to_linear(float c) {
    return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F);
}
glm::vec3 hex(unsigned rgb) {
    return {srgb_to_linear(static_cast<float>((rgb >> 16U) & 0xFFU) / 255.0F),
            srgb_to_linear(static_cast<float>((rgb >> 8U) & 0xFFU) / 255.0F),
            srgb_to_linear(static_cast<float>(rgb & 0xFFU) / 255.0F)};
}

// gi_room.json's colours: ground, white, red, green, yellow.
const std::array<glm::vec3, 5>& colors() {
    static const std::array<glm::vec3, 5> c{hex(0x6f6a5e), hex(0xd9d4ca), hex(0xb3332b),
                                            hex(0x3d8a3f), hex(0xd8b23a)};
    return c;
}

// gi_room.json's cubes: centre and scale (a unit cube scaled).
Box cube(glm::vec3 c, glm::vec3 s, int material) { return {c - 0.5F * s, c + 0.5F * s, material}; }

std::vector<Box> gi_room_boxes() {
    if (std::getenv("NOFLOOR")) return {
        cube({0, -0.5F, 0}, {60, 1, 60}, 1),
        cube({-5.15F, 2, 0}, {0.3F, 4, 8.6F}, 2), cube({5.15F, 2, 0}, {0.3F, 4, 8.6F}, 3),
        cube({0, 2, -4.15F}, {10.6F, 4, 0.3F}, 1), cube({0, 2, 4.15F}, {10.6F, 4, 0.3F}, 1),
        cube({-3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 1), cube({3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 1),
        cube({0, 4.15F, 2.15F}, {3, 0.3F, 4.3F}, 1), cube({0, 4.15F, -3.35F}, {3, 0.3F, 1.9F}, 1),
        cube({-2.2F, std::getenv("PH") ? 0.5F * static_cast<float>(std::atof(std::getenv("PH"))) : 1.1F, -1.8F}, {1, std::getenv("PH") ? static_cast<float>(std::atof(std::getenv("PH"))) : 2.2F, 1}, 1), cube({2, 0.5F, -2.4F}, {1.2F, 1, 1.2F}, 4)};
    return {
        cube({0, -0.5F, 0}, {60, 1, 60}, 0),            // ground
        cube({0, 0.05F, 0}, {10.6F, 0.1F, 8.6F}, 1),     // floor
        cube({-5.15F, 2, 0}, {0.3F, 4, 8.6F}, 2),        // wall_red
        cube({5.15F, 2, 0}, {0.3F, 4, 8.6F}, 3),         // wall_green
        cube({0, 2, -4.15F}, {10.6F, 4, 0.3F}, 1),       // wall_back
        cube({0, 2, 4.15F}, {10.6F, 4, 0.3F}, 1),        // wall_front
        cube({-3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 1),  // ceiling_left
        cube({3.4F, 4.15F, 0}, {3.8F, 0.3F, 8.6F}, 1),   // ceiling_right
        cube({0, 4.15F, 2.15F}, {3, 0.3F, 4.3F}, 1),     // ceiling_front
        cube({0, 4.15F, -3.35F}, {3, 0.3F, 1.9F}, 1),    // ceiling_back
        cube({-2.2F, 1.1F, -1.8F}, {1, 2.2F, 1}, 1),     // pillar
        cube({2, 0.5F, -2.4F}, {1.2F, 1, 1.2F}, 4),      // block
    };
}

r::DirectionalLightParams gi_room_sun() {
    r::DirectionalLightParams light;
    light.direction = {0.92F, 0.37F, 0.11F, 0.0F}; // toward the sun
    light.color = {1.0F, 0.96F, 0.9F, 3.0F};
    light.ambient = glm::vec4(0.3F, 0.4F, 0.6F, 0.0F) * (std::getenv("SKYK") ? static_cast<float>(std::atof(std::getenv("SKYK"))) : 1.0F); // flat sky
    return light;
}

TracedScene gi_room_traced() {
    TracedScene s;
    for (const Box& b : gi_room_boxes()) {
        s.boxes.push_back({b.lo, b.hi, colors()[static_cast<std::size_t>(b.material)]});
    }
    const r::DirectionalLightParams sun = gi_room_sun();
    s.sun_to = glm::normalize(glm::vec3(sun.direction));
    s.sun_irradiance = glm::vec3(sun.color) * sun.color.w;
    s.sky = glm::vec3(sun.ambient);
    return s;
}

occ::Camera gi_room_camera() {
    return occ::look_at({0.0F, 1.7F, 3.2F}, {0.0F, 1.3F, -4.0F}, 78.0F);
}

r::GiSettings gi_room_gi() {
    r::GiSettings gi; // the defaults gi_room.json runs with
    gi.enabled = true;
    gi.hysteresis = 0.5F; // converge in a few frames
    gi.update_period = 1;
    if (const char* e = std::getenv("NB")) gi.normal_bias = static_cast<float>(std::atof(e));
    if (const char* e = std::getenv("VB")) gi.view_bias = static_cast<float>(std::atof(e));
    if (std::getenv("NOREL")) gi.relocation = false;
    if (std::getenv("NOCLS")) gi.classification = false;
    if (const char* e = std::getenv("HYST")) { gi.hysteresis = static_cast<float>(std::atof(e)); gi.update_period = 4; }
    if (const char* e = std::getenv("SPACING")) { gi.probe_spacing_m = static_cast<float>(std::atof(e)); gi.probes_xz = 32; gi.probes_y = 16; gi.cascades = 1; }
    return gi;
}

// The cache's E / pi under each pixel: (GI on - GI at intensity 0) / albedo.
struct IndirectImage {
    quat::test::HostImage on;
    quat::test::HostImage off;
};

std::expected<IndirectImage, Error> render_indirect(quat::test::GpuContext& g, const Scene& scene,
                                                    int frames) {
    auto passes = make_passes(g);
    if (!passes) return std::unexpected(passes.error());
    r::GiSettings gi = gi_room_gi();
    auto on = render(g, *passes, scene, gi_room_sun(), gi, frames);
    if (!on) return std::unexpected(on.error());
    gi.intensity = 0.0F;
    auto off = render(g, *passes, scene, gi_room_sun(), gi, 2);
    if (!off) return std::unexpected(off.error());
    return IndirectImage{std::move(on->last), std::move(off->last)};
}

struct Sample {
    const char* name;
    glm::vec3   position;
    glm::vec3   normal;
    int         material;
};

// Points the camera sees, on the surfaces #413 names: the pillar's two
// visible faces and the floor at its base, the back wall, the floor in the
// open, and the ceiling beside the skylight.
const std::array<Sample, 7>& samples() {
    static const std::array<Sample, 7> s{{
        {"pillar +z face", {-2.2F, 1.1F, -1.3F}, {0, 0, 1}, 1},
        {"pillar +x face", {-1.7F, 1.1F, -1.6F}, {1, 0, 0}, 1},
        {"floor at the pillar", {-2.2F, 0.1F, -1.1F}, {0, 1, 0}, 1},
        {"floor in the open", {0.0F, 0.1F, 0.5F}, {0, 1, 0}, 1},
        {"back wall", {-0.5F, 1.1F, -4.0F}, {0, 0, 1}, 1},
        {"back wall low", {0.5F, 0.4F, -4.0F}, {0, 0, 1}, 1},
        {"ceiling by the skylight", {-2.2F, 4.0F, -1.0F}, {0, -1, 0}, 1},
    }};
    return s;
}

glm::vec3 cache_indirect(const IndirectImage& img, const occ::Camera& cam, const Sample& s) {
    const glm::vec3 albedo = colors()[static_cast<std::size_t>(s.material)];
    return (at(img.on, cam, s.position) - at(img.off, cam, s.position)) / albedo;
}

// The cache's indirect light on gi-room's surfaces matches the path-traced
// ground truth (WIP #413: disabled until the voxel fix lands; it fails on
// master and on the directional-voxel WIP).
TEST(GpuGiRoom, DISABLED_IndirectLightMatchesAPathTracedReference) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = gi_room_camera();
    auto scene = make_scene(*g, gi_room_boxes(), {colors().begin(), colors().end()}, cam);
    ASSERT_OK(scene);
    auto img = render_indirect(*g, *scene, std::getenv("FRAMES") ? std::atoi(std::getenv("FRAMES")) : 24);
    ASSERT_OK(img);
    const TracedScene traced = gi_room_traced();
    for (const Sample& s : samples()) {
        const float got = luminance(cache_indirect(*img, cam, s));
        const float want = luminance(quat::test::gi::reference_indirect(traced, s.position, s.normal, 20000));
        std::printf("[ GI ] %-24s cache %.4f reference %.4f ratio %.2f\n", s.name, got, want,
                    got / want);
        EXPECT_GT(got, 0.75F * want) << s.name;
        EXPECT_LT(got, 1.33F * want) << s.name;
    }
}

// Writes the cache's and the path tracer's E / pi luminance per pixel as
// PGM images (QUAT_GI_DUMP_DIR, default the working directory), for
// looking at where they part.
TEST(GpuGiRoom, DISABLED_DumpIndirectAgainstReference) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = gi_room_camera();
    auto scene = make_scene(*g, gi_room_boxes(), {colors().begin(), colors().end()}, cam);
    ASSERT_OK(scene);
    auto img = render_indirect(*g, *scene, 24);
    ASSERT_OK(img);
    const TracedScene traced = gi_room_traced();
    const glm::mat4 inv = glm::inverse(cam.view_proj);
    const unsigned w = k_extent.width;
    const unsigned h = k_extent.height;
    std::vector<float> gpu(w * h, 0.0F);
    std::vector<float> ref(w * h, 0.0F);
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            const glm::vec2 ndc((static_cast<float>(x) + 0.5F) / static_cast<float>(w) * 2.0F - 1.0F,
                                (static_cast<float>(y) + 0.5F) / static_cast<float>(h) * 2.0F - 1.0F);
            const glm::vec4 far_h = inv * glm::vec4(ndc, 1.0F, 1.0F);
            const glm::vec3 dir = glm::normalize(glm::vec3(far_h) / far_h.w - cam.position);
            const auto hit = quat::test::gi::first_hit(traced, cam.position, dir);
            if (hit.box < 0) continue;
            const glm::vec3 albedo = traced.boxes[static_cast<std::size_t>(hit.box)].albedo;
            const glm::vec3 d = (glm::vec3(img->on.rgba16f(x, y)) - glm::vec3(img->off.rgba16f(x, y))) / albedo;
            gpu[y * w + x] = luminance(d);
            ref[y * w + x] = luminance(quat::test::gi::reference_indirect(traced, hit.position, hit.normal, 1024, y * w + x));
        }
    }
    const char* dir_env = std::getenv("QUAT_GI_DUMP_DIR");
    const std::string dir = dir_env != nullptr ? dir_env : ".";
    // Scaled to the reference's median: the skylight's sunlit frame would
    // leave the room black under its peak.
    std::vector<float> sorted = ref;
    std::sort(sorted.begin(), sorted.end());
    const float peak = std::max(4.0F * sorted[sorted.size() / 2], 1e-6F);
    for (const auto& [name, data] : {std::pair{"gi_room_cache.pgm", &gpu}, std::pair{"gi_room_reference.pgm", &ref}}) {
        std::ofstream f(dir + "/" + name, std::ios::binary);
        f << "P5\n" << w << " " << h << "\n255\n";
        for (const float v : *data) {
            f.put(static_cast<char>(static_cast<unsigned char>(std::clamp(std::sqrt(v / peak), 0.0F, 1.0F) * 255.0F)));
        }
    }
    std::printf("[ GI ] dumped to %s (sqrt of E/pi luminance over 4x the reference median, %.4f)\n",
                dir.c_str(), peak);
}

glm::vec3 oct_decode(glm::vec2 uv) {
    glm::vec3 d(uv, 1.0F - std::abs(uv.x) - std::abs(uv.y));
    if (d.z < 0.0F) {
        d.x = (1.0F - std::abs(uv.y)) * (uv.x >= 0.0F ? 1.0F : -1.0F);
        d.y = (1.0F - std::abs(uv.x)) * (uv.y >= 0.0F ? 1.0F : -1.0F);
    }
    return glm::normalize(d);
}

// Every level-0 probe in the room: its state, offset and irradiance per
// atlas texel against the path tracer at the probe's position (#413).
TEST(GpuGiRoom, DISABLED_ProbesAgainstReference) {
    QUAT_REQUIRE_GPU(g);
    const occ::Camera cam = gi_room_camera();
    auto scene = make_scene(*g, gi_room_boxes(), {colors().begin(), colors().end()}, cam);
    ASSERT_OK(scene);
    auto passes = make_passes(*g);
    ASSERT_OK(passes);
    const r::GiSettings gi = gi_room_gi();
    auto on = render(*g, *passes, *scene, gi_room_sun(), gi,
                     std::getenv("FRAMES") ? std::atoi(std::getenv("FRAMES")) : 24);
    ASSERT_OK(on);
    const rhi::GpuImage* irr = passes->probes.irradiance_atlas();
    const rhi::GpuImage* dat = passes->probes.probe_data_atlas();
    auto ia = quat::test::read_rgba16f_volume(*g, irr->handle(), irr->extent());
    auto da = quat::test::read_rgba16f_volume(*g, dat->handle(), dat->extent());
    ASSERT_OK(ia);
    ASSERT_OK(da);
    const TracedScene traced = gi_room_traced();
    const r::ProbeGrid& grid = passes->probes.cascade().finest();
    const glm::ivec3 n = grid.counts;
    const int t = r::k_irradiance_texels;
    for (int z = 0; z < n.z; ++z) {
        for (int y = 0; y < n.y; ++y) {
            for (int x = 0; x < n.x; ++x) {
                const glm::ivec3 local(x, y, z);
                const glm::vec3 w = glm::vec3(grid.base + local) * grid.spacing;
                if (w.x < -5.5F || w.x > 5.5F || w.z < -4.5F || w.z > 4.5F || w.y < -0.1F || w.y > 4.6F) continue;
                const glm::ivec3 slot = ((grid.base + local) % n + n) % n;
                const glm::ivec2 tile(slot.x + n.x * slot.y, slot.z);
                const glm::vec4 d = (*da)[static_cast<std::size_t>(tile.y) * dat->extent().width + static_cast<std::size_t>(tile.x)];
                const glm::vec3 pos = w + glm::vec3(d) * grid.spacing;
                float got = 0.0F, want = 0.0F, worst = 1.0F, down_c = 0.0F, down_r = 0.0F;
                glm::vec3 worst_dir(0.0F);
                for (int ty = 0; ty < t; ++ty) {
                    for (int tx = 0; tx < t; ++tx) {
                        const glm::vec2 uv = (glm::vec2(tx, ty) + 0.5F) / static_cast<float>(t) * 2.0F - 1.0F;
                        const glm::vec3 dir = oct_decode(uv);
                        const glm::ivec2 texel = tile * (t + 2) + 1 + glm::ivec2(tx, ty);
                        const float c = luminance(glm::vec3((*ia)[static_cast<std::size_t>(texel.y) * irr->extent().width + static_cast<std::size_t>(texel.x)]));
                        const float rf = luminance(quat::test::gi::reference_indirect(traced, pos, dir, 2000, static_cast<std::uint32_t>(tx + 7 * ty)));
                        if (dir.y < -0.7F) { down_c += c; down_r += rf; }
                        got += c;
                        want += rf;
                        const float ratio = c / std::max(rf, 1e-5F);
                        if (std::abs(std::log(ratio)) > std::abs(std::log(worst))) { worst = ratio; worst_dir = dir; }
                    }
                }
                std::printf("[ PROBE ] (%5.1f %4.1f %5.1f) -> (%5.2f %5.2f %5.2f) %s mean %.4f ref %.4f ratio %.2f worst %.2f toward (%4.1f %4.1f %4.1f) down %.2f\n",
                            w.x, w.y, w.z, pos.x, pos.y, pos.z, d.w < 0.5F ? "on " : "OFF", got / (t * t), want / (t * t), got / std::max(want, 1e-6F), worst,
                            worst_dir.x, worst_dir.y, worst_dir.z, down_c / std::max(down_r, 1e-6F));
            }
        }
    }
}

} // namespace
